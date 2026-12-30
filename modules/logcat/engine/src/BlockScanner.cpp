#include "BlockScanner.h"

#include <bit>
#include <charconv>
#include <memory>
#include <span>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>

#include "BlockProcessor.h"
#include "iv/logcat/core/LineBits.h"
#include "iv/logcat/core/LogcatLine.h"

namespace iv::logcat {
namespace {

// The number that an ID is written as. None for one that is too large.
std::optional<uint32_t> numberOf(const std::string_view i_text) {
  uint32_t value = 0U;
  const char* const end = std::to_address(i_text.end());
  const auto [stop, error] =
      std::from_chars(std::to_address(i_text.begin()), end, value);
  if (error != std::errc{} || stop != end) {
    return std::nullopt;
  }
  return value;
}

// Counts pairs of numbers, those of a tag and of an ID.
class PairCounter {
 public:
  void add(const uint32_t i_tag, const uint32_t i_id) {
    const uint64_t key = (uint64_t{i_tag} << 32U) | i_id;
    // Lines of one writer often come one after another.
    if (m_last == nullptr || key != m_lastKey) {
      m_last = &m_lines[key];
      m_lastKey = key;
    }
    ++*m_last;
  }

  // The pairs, each ID the number that i_idOf(id) gives. Those without one are
  // left out.
  template <class IdOf>
  std::vector<TagIdLines> pairs(const IdOf i_idOf) const {
    std::vector<TagIdLines> pairs;
    pairs.reserve(m_lines.size());
    for (const auto& [key, lines] : m_lines) {
      if (const std::optional<uint32_t> id =
              i_idOf(static_cast<uint32_t>(key))) {
        pairs.push_back({static_cast<uint32_t>(key >> 32U), *id, lines});
      }
    }
    return pairs;
  }

 private:
  // A map keeps its values where they are when it grows.
  std::unordered_map<uint64_t, uint64_t> m_lines;
  uint64_t* m_last = nullptr;
  uint64_t m_lastKey = 0U;
};

LineId idOf(const LayeredBlock& i_block, const uint64_t i_line) {
  return {i_block.position.fileIndex, i_block.position.firstLine + i_line};
}

}  // namespace

BlockScanner::BlockScanner(ports::FileSystem& i_files,
                           std::vector<ports::FileRef> i_refs,
                           std::shared_ptr<const CacheFolders> i_caches)
    : m_reader(i_files, std::move(i_refs), std::move(i_caches)) {}

std::expected<void, base::Error> BlockScanner::begin(
    const ScanRequest& i_request) {
  m_search.reset();
  if (const auto* const count = std::get_if<CountLinesByTag>(&i_request)) {
    m_countId = count->id;
    return {};
  }
  std::vector<Filter> filters{Filter{0U, FILTER_KIND_POSITIVE, true,
                                     std::get<FindLines>(i_request).where}};
  auto evaluator = FilterEvaluator::create(filters);
  if (!evaluator) {
    return std::unexpected(std::move(evaluator.error().error));
  }
  m_search.emplace(Search{std::move(filters), std::move(*evaluator)});
  return {};
}

std::expected<BlockScan, base::Error> BlockScanner::scan(
    const LayeredBlock& i_block, const size_t i_maxRows) {
  if (!m_search) {
    return count(i_block);
  }
  return i_block.packed ? find(*m_search, i_block, i_maxRows)
                        : findInText(*m_search, i_block, i_maxRows);
}

std::expected<BlockScan, base::Error> BlockScanner::count(
    const LayeredBlock& i_block) {
  BlockScan found;
  PairCounter counter;
  if (!i_block.packed) {
    if (auto parsed = parse(i_block); !parsed) {
      return std::unexpected(std::move(parsed.error()));
    }
    std::unordered_map<std::string_view, uint32_t> tags;
    for (const LogLine& line : m_buffer.parsed) {
      const std::optional<uint32_t> id =
          numberOf(m_countId == TAG_COUNT_ID_PID ? line.pid : line.tid);
      if (line.level == LOG_LEVEL_UNKNOWN || !id) {
        continue;
      }
      const auto [tag, isNew] =
          tags.try_emplace(line.tag, static_cast<uint32_t>(tags.size()));
      if (isNew) {
        found.tags.emplace_back(line.tag);
      }
      counter.add(tag->second, *id);
    }
    found.pairs =
        counter.pairs([](const uint32_t i_id) { return std::optional(i_id); });
    return found;
  }

  // A block of the cache has each tag and each ID once, in its dictionaries:
  // the lines are counted by their numbers there.
  const ColumnField idField =
      m_countId == TAG_COUNT_ID_PID ? COLUMN_PID : COLUMN_TID;
  ColumnParts parts;
  parts.fields[COLUMN_TAG] = true;
  parts.fields[idField] = true;
  if (auto decoded = decode(i_block, parts); !decoded) {
    return std::unexpected(std::move(decoded.error()));
  }
  const ColumnBlock& columns = m_buffer.columns;
  const std::vector<uint32_t>& tags = columns.numbers[COLUMN_TAG];
  const std::vector<uint32_t>& ids = columns.numbers[idField];
  for (size_t line = 0U; line < columns.lineCount; ++line) {
    if (tags[line] != NO_FIELD_NUMBER && ids[line] != NO_FIELD_NUMBER) {
      counter.add(tags[line], ids[line]);
    }
  }
  const std::vector<std::string_view>& idTexts = columns.dictionaries[idField];
  found.pairs = counter.pairs(
      [&idTexts](const uint32_t i_id) { return numberOf(idTexts[i_id]); });
  found.tags.assign(columns.dictionaries[COLUMN_TAG].begin(),
                    columns.dictionaries[COLUMN_TAG].end());
  return found;
}

std::expected<BlockScan, base::Error> BlockScanner::find(
    Search& o_search, const LayeredBlock& i_block, const size_t i_maxRows) {
  BlockScan found;
  if (!FilterEvaluator::mayPass(o_search.filters, i_block.packed->summary)) {
    return found;  // it has no line of the levels asked for
  }
  const ColumnSet& needs = o_search.evaluator.needs();
  ColumnParts parts;
  parts.fields = needs.fields;
  parts.messages = needs.messages;
  parts.clocks = needs.clocks;
  if (auto decoded = decode(i_block, parts); !decoded) {
    return std::unexpected(std::move(decoded.error()));
  }
  const ColumnBlock& columns = m_buffer.columns;
  std::vector<uint64_t> bits = LineBits::create(columns.lineCount);
  if (auto done = o_search.evaluator.evaluate(columns, {}, bits); !done) {
    return std::unexpected(std::move(done.error()));
  }
  std::vector<size_t> lines;
  for (size_t word = 0U; word < bits.size(); ++word) {
    for (uint64_t rest = bits[word]; rest != 0U && lines.size() < i_maxRows;
         rest &= rest - 1U) {
      const size_t line =
          word * 64U + static_cast<size_t>(std::countr_zero(rest));
      if (columns.levels[line] != LOG_LEVEL_UNKNOWN) {
        lines.push_back(line);
      }
    }
  }
  if (lines.empty()) {
    return found;
  }
  // Only a block with a line to give is decoded whole.
  if (auto decoded = decode(i_block, ColumnParts::all()); !decoded) {
    return std::unexpected(std::move(decoded.error()));
  }
  found.rows.reserve(lines.size());
  std::array<char, CLOCK_TEXT_SIZE> clock{};
  for (const size_t line : lines) {
    std::string text;
    LogcatLine::build(columns.line(line, clock), text);
    found.rows.push_back(
        BlockProcessor::rowOf(std::move(text), idOf(i_block, line)));
  }
  return found;
}

std::expected<BlockScan, base::Error> BlockScanner::findInText(
    Search& o_search, const LayeredBlock& i_block, const size_t i_maxRows) {
  if (auto parsed = parse(i_block); !parsed) {
    return std::unexpected(std::move(parsed.error()));
  }
  BlockScan found;
  for (size_t line = 0U;
       line < m_buffer.parsed.size() && found.rows.size() < i_maxRows; ++line) {
    const LogLine& parsed = m_buffer.parsed[line];
    if (parsed.level != LOG_LEVEL_UNKNOWN &&
        o_search.evaluator.isVisible(parsed)) {
      found.rows.push_back(
          BlockProcessor::rowOf(std::string(parsed.text), idOf(i_block, line)));
    }
  }
  return found;
}

std::expected<void, base::Error> BlockScanner::decode(
    const LayeredBlock& i_block, const ColumnParts& i_parts) {
  if (auto read = m_reader.read(i_block, i_parts.frames(), m_buffer.bytes);
      !read) {
    return read;
  }
  return m_buffer.codec.decodeColumns(m_buffer.bytes, *i_block.packed, i_parts,
                                      m_buffer.columns);
}

std::expected<void, base::Error> BlockScanner::parse(
    const LayeredBlock& i_block) {
  if (auto read = m_reader.read(i_block, DECODE_ALL, m_buffer.bytes); !read) {
    return read;
  }
  BlockProcessor::parse(m_buffer.bytes, m_buffer.parsed, m_buffer.lengths);
  return {};
}

}  // namespace iv::logcat
