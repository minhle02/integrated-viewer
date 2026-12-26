// A prototype of the cache's block format
// (docs/features/engine-cache/INTENT.md, "Format"), to measure it before it
// is designed. Not product code.
//
//   iv_cache_proto [--repeat N] [--search[-i] PATTERN]... FILE...
//
// It also searches each pattern in the lines as written, in the lines rebuilt
// from the cache, and in the messages alone, and says where the first two
// find different lines. Without --search it uses patterns of each kind.
//
// The files are cut into blocks of at most 1 MiB of text, and a new block
// starts when the date changes. Each block is complete on its own, as three
// frames, each compressed with zstd level 3:
//
//   meta      line count, start offset, date, and the PID, TID and tag
//             dictionaries of the block
//   columns   one column after another: levels, PID, TID and tag numbers,
//             times as signed differences in ms, line lengths
//   messages  the messages, one per line, joined by '\n'
//
// Every stage runs on one thread, one block at a time, as the engine will. The
// timings are the median of the repeats, in MiB of log text per second.

#include <zstd.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <print>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "iv/logcat/core/LogLine.h"
#include "iv/logcat/core/LogLineParser.h"
#include "iv/logcat/core/TextMatch.h"
#include "iv/logcat/core/TextMatcher.h"

namespace {

using iv::logcat::LogLevel;
using iv::logcat::LogLine;
using iv::logcat::LogLineParser;

constexpr size_t BLOCK_BYTES = size_t{1} << 20U;
constexpr int ZSTD_LEVEL = 3;
constexpr double MIB = 1024.0 * 1024.0;
constexpr std::string_view LEVEL_LETTERS = "?VDIWEFS";

// One line of a file, and where it is.
struct SourceLine {
  std::string_view text;  // without its line ending
  uint64_t offset = 0U;   // in the file
  uint32_t length = 0U;   // with its line ending
};

// Lines of one file, cut into blocks.
struct Block {
  std::vector<SourceLine> lines;
  uint64_t bytes = 0U;
};

// A block as stored: three compressed frames, and the sizes they decompress to.
struct StoredBlock {
  std::array<std::vector<std::byte>, 3U> frames;
  std::array<size_t, 3U> rawSizes{};
};

// What a decoded block holds, in columns.
struct Columns {
  uint32_t lineCount = 0U;
  uint64_t startOffset = 0U;
  std::string_view date;
  std::vector<std::string_view> pids;
  std::vector<std::string_view> tids;
  std::vector<std::string_view> tags;
  std::vector<uint8_t> levels;
  std::vector<uint32_t> pid;
  std::vector<uint32_t> tid;
  std::vector<uint32_t> tag;
  std::vector<int64_t> time;  // ms of the day, -1 for a line that is not logcat
  std::vector<uint32_t> length;
};

// Buffers kept from block to block, as one worker thread would keep them.
struct Worker {
  ZSTD_CCtx* compress = ZSTD_createCCtx();
  ZSTD_DCtx* decompress = ZSTD_createDCtx();
  std::array<std::vector<std::byte>, 3U> raw;
  Columns columns;
  std::vector<std::string_view> messages;
  std::string rebuilt;
};

// --- bytes ---------------------------------------------------------------

void putVarint(std::vector<std::byte>& o_out, uint64_t i_value) {
  while (i_value >= 0x80U) {
    o_out.push_back(static_cast<std::byte>((i_value & 0x7FU) | 0x80U));
    i_value >>= 7U;
  }
  o_out.push_back(static_cast<std::byte>(i_value));
}

uint64_t getVarint(std::span<const std::byte>& o_in) {
  uint64_t value = 0U;
  for (uint32_t shift = 0U; !o_in.empty(); shift += 7U) {
    const auto byte = static_cast<uint64_t>(o_in.front());
    o_in = o_in.subspan(1U);
    value |= (byte & 0x7FU) << shift;
    if ((byte & 0x80U) == 0U) {
      break;
    }
  }
  return value;
}

uint64_t zigzag(const int64_t i_value) {
  return (static_cast<uint64_t>(i_value) << 1U) ^
         (i_value < 0 ? ~uint64_t{0U} : uint64_t{0U});
}

int64_t unzigzag(const uint64_t i_value) {
  return static_cast<int64_t>((i_value >> 1U) ^
                              (uint64_t{0U} - (i_value & 1U)));
}

void putText(std::vector<std::byte>& o_out, const std::string_view i_text) {
  putVarint(o_out, i_text.size());
  const auto* const begin = reinterpret_cast<const std::byte*>(i_text.data());
  o_out.insert(o_out.end(), begin, begin + i_text.size());
}

std::string_view getText(std::span<const std::byte>& o_in) {
  const auto size = static_cast<size_t>(getVarint(o_in));
  const std::string_view text(reinterpret_cast<const char*>(o_in.data()), size);
  o_in = o_in.subspan(size);
  return text;
}

// --- time ----------------------------------------------------------------

// "HH:MM:SS.mmm" in ms of the day, or -1 if it is written otherwise.
int64_t msOf(const std::string_view i_clock) {
  if (i_clock.size() != 12U || i_clock[2] != ':' || i_clock[5] != ':' ||
      i_clock[8] != '.') {
    return -1;
  }
  const auto digits = [&i_clock](const size_t i_at, const size_t i_count) {
    int64_t value = 0;
    for (size_t index = i_at; index < i_at + i_count; ++index) {
      value = value * 10 + (i_clock[index] - '0');
    }
    return value;
  };
  return ((digits(0U, 2U) * 60 + digits(3U, 2U)) * 60 + digits(6U, 2U)) * 1000 +
         digits(9U, 3U);
}

// "HH:MM:SS.mmm", digit by digit.
void appendClock(std::string& o_out, const int64_t i_ms) {
  const std::array<int64_t, 4U> parts{i_ms / 3600000, i_ms / 60000 % 60,
                                      i_ms / 1000 % 60, i_ms % 1000};
  char text[12];
  const auto put = [&text](const size_t i_at, int64_t i_value,
                           const size_t i_digits) {
    for (size_t digit = i_digits; digit > 0U; --digit) {
      text[i_at + digit - 1U] = static_cast<char>('0' + i_value % 10);
      i_value /= 10;
    }
  };
  put(0U, parts[0], 2U);
  text[2] = ':';
  put(3U, parts[1], 2U);
  text[5] = ':';
  put(6U, parts[2], 2U);
  text[8] = '.';
  put(9U, parts[3], 3U);
  o_out.append(text, sizeof(text));
}

// --- blocks --------------------------------------------------------------

std::vector<SourceLine> linesOf(const std::string_view i_file) {
  std::vector<SourceLine> lines;
  uint64_t offset = 0U;
  while (offset < i_file.size()) {
    const size_t end = i_file.find('\n', static_cast<size_t>(offset));
    const size_t stop = end == std::string_view::npos ? i_file.size() : end;
    std::string_view text = i_file.substr(static_cast<size_t>(offset),
                                          stop - static_cast<size_t>(offset));
    const uint64_t next =
        end == std::string_view::npos ? i_file.size() : end + 1U;
    if (text.ends_with('\r')) {
      text.remove_suffix(1U);
    }
    lines.push_back({text, offset, static_cast<uint32_t>(next - offset)});
    offset = next;
  }
  return lines;
}

// Cuts at 1 MiB, and where the date changes. Lines that are not logcat stay
// where they are.
std::vector<Block> blocksOf(const std::vector<SourceLine>& i_lines) {
  std::vector<Block> blocks(1U);
  std::string_view date;
  for (const SourceLine& line : i_lines) {
    const LogLine parsed = LogLineParser::read(line.text);
    Block* block = &blocks.back();
    const bool full = block->bytes + line.length > BLOCK_BYTES;
    const bool newDate =
        !parsed.date.empty() && !date.empty() && parsed.date != date;
    if (!block->lines.empty() && (full || newDate)) {
      blocks.emplace_back();
      block = &blocks.back();
      date = {};
    }
    if (!parsed.date.empty() && date.empty()) {
      date = parsed.date;
    }
    block->lines.push_back(line);
    block->bytes += line.length;
  }
  if (blocks.back().lines.empty()) {
    blocks.pop_back();
  }
  return blocks;
}

uint32_t numberOf(std::unordered_map<std::string_view, uint32_t>& o_numbers,
                  std::vector<std::string_view>& o_order,
                  const std::string_view i_text) {
  const auto [found, added] =
      o_numbers.try_emplace(i_text, static_cast<uint32_t>(o_order.size()));
  if (added) {
    o_order.push_back(i_text);
  }
  return found->second;
}

StoredBlock encode(const Block& i_block, const std::vector<LogLine>& i_parsed,
                   Worker& o_worker) {
  std::unordered_map<std::string_view, uint32_t> pidNumbers;
  std::unordered_map<std::string_view, uint32_t> tidNumbers;
  std::unordered_map<std::string_view, uint32_t> tagNumbers;
  std::vector<std::string_view> pids;
  std::vector<std::string_view> tids;
  std::vector<std::string_view> tags;
  const size_t count = i_parsed.size();
  std::vector<uint8_t> levels(count);
  std::vector<uint32_t> pid(count);
  std::vector<uint32_t> tid(count);
  std::vector<uint32_t> tag(count);
  std::string_view date;

  auto& [meta, columns, messages] = o_worker.raw;
  meta.clear();
  columns.clear();
  messages.clear();
  for (size_t index = 0U; index < count; ++index) {
    const LogLine& line = i_parsed[index];
    levels[index] = static_cast<uint8_t>(line.level);
    if (line.level != iv::logcat::LOG_LEVEL_UNKNOWN) {
      pid[index] = numberOf(pidNumbers, pids, line.pid);
      tid[index] = numberOf(tidNumbers, tids, line.tid);
      tag[index] = numberOf(tagNumbers, tags, line.tag);
      if (date.empty()) {
        date = line.date;
      }
    }
  }

  putVarint(meta, count);
  putVarint(meta, i_block.lines.front().offset);
  putText(meta, date);
  for (const auto* const dictionary : {&pids, &tids, &tags}) {
    putVarint(meta, dictionary->size());
    for (const std::string_view text : *dictionary) {
      putText(meta, text);
    }
  }

  for (const uint8_t level : levels) {
    columns.push_back(static_cast<std::byte>(level));
  }
  for (const auto* const column : {&pid, &tid, &tag}) {
    for (const uint32_t number : *column) {
      putVarint(columns, number);
    }
  }
  int64_t before = 0;
  for (const LogLine& line : i_parsed) {
    const int64_t ms = line.level == iv::logcat::LOG_LEVEL_UNKNOWN
                           ? before
                           : msOf(line.clockTime);
    putVarint(columns, zigzag(ms - before));
    before = ms;
  }
  for (const SourceLine& line : i_block.lines) {
    putVarint(columns, line.length);
  }

  for (size_t index = 0U; index < count; ++index) {
    const std::string_view message = i_parsed[index].message;
    const auto* const begin =
        reinterpret_cast<const std::byte*>(message.data());
    messages.insert(messages.end(), begin, begin + message.size());
    if (index + 1U < count) {
      messages.push_back(std::byte{'\n'});
    }
  }

  StoredBlock stored;
  for (size_t frame = 0U; frame < 3U; ++frame) {
    const std::vector<std::byte>& raw = o_worker.raw[frame];
    stored.rawSizes[frame] = raw.size();
    stored.frames[frame].resize(ZSTD_compressBound(raw.size()));
    const size_t written = ZSTD_compressCCtx(
        o_worker.compress, stored.frames[frame].data(),
        stored.frames[frame].size(), raw.data(), raw.size(), ZSTD_LEVEL);
    if (ZSTD_isError(written) != 0U) {
      std::println(stderr, "compress: {}", ZSTD_getErrorName(written));
      std::exit(EXIT_FAILURE);
    }
    stored.frames[frame].resize(written);
  }
  return stored;
}

std::span<const std::byte> inflate(const StoredBlock& i_stored,
                                   const size_t i_frame, Worker& o_worker) {
  std::vector<std::byte>& raw = o_worker.raw[i_frame];
  raw.resize(i_stored.rawSizes[i_frame]);
  const size_t read = ZSTD_decompressDCtx(
      o_worker.decompress, raw.data(), raw.size(),
      i_stored.frames[i_frame].data(), i_stored.frames[i_frame].size());
  if (ZSTD_isError(read) != 0U) {
    std::println(stderr, "decompress: {}", ZSTD_getErrorName(read));
    std::exit(EXIT_FAILURE);
  }
  return raw;
}

// What a filter needs: the meta and columns frames, not the messages.
void decodeColumns(const StoredBlock& i_stored, Worker& o_worker) {
  Columns& columns = o_worker.columns;
  std::span<const std::byte> meta = inflate(i_stored, 0U, o_worker);
  columns.lineCount = static_cast<uint32_t>(getVarint(meta));
  columns.startOffset = getVarint(meta);
  columns.date = getText(meta);
  for (auto* const dictionary : {&columns.pids, &columns.tids, &columns.tags}) {
    dictionary->resize(static_cast<size_t>(getVarint(meta)));
    for (std::string_view& text : *dictionary) {
      text = getText(meta);
    }
  }

  const size_t count = columns.lineCount;
  std::span<const std::byte> in = inflate(i_stored, 1U, o_worker);
  columns.levels.resize(count);
  for (uint8_t& level : columns.levels) {
    level = static_cast<uint8_t>(in.front());
    in = in.subspan(1U);
  }
  for (auto* const column : {&columns.pid, &columns.tid, &columns.tag}) {
    column->resize(count);
    for (uint32_t& number : *column) {
      number = static_cast<uint32_t>(getVarint(in));
    }
  }
  columns.time.resize(count);
  int64_t ms = 0;
  for (size_t index = 0U; index < count; ++index) {
    ms += unzigzag(getVarint(in));
    columns.time[index] =
        columns.levels[index] == iv::logcat::LOG_LEVEL_UNKNOWN ? -1 : ms;
  }
  columns.length.resize(count);
  for (uint32_t& length : columns.length) {
    length = static_cast<uint32_t>(getVarint(in));
  }
}

// How a line is rebuilt.
enum Layout : uint8_t {
  LAYOUT_WRITTEN = 0,  // as logcat writes it: padded, with ": "
  LAYOUT_SHOWN,        // as the table shows it: fields joined by one space
};

// What a fetch, a copy or a search needs: every line, rebuilt as text.
void decodeLines(const StoredBlock& i_stored, Worker& o_worker,
                 const Layout i_layout = LAYOUT_WRITTEN) {
  decodeColumns(i_stored, o_worker);
  const Columns& columns = o_worker.columns;
  const std::span<const std::byte> raw = inflate(i_stored, 2U, o_worker);
  const std::string_view text(reinterpret_cast<const char*>(raw.data()),
                              raw.size());
  o_worker.messages.clear();
  size_t start = 0U;
  for (uint32_t line = 0U; line < columns.lineCount; ++line) {
    const size_t end = std::min(text.find('\n', start), text.size());
    o_worker.messages.push_back(text.substr(start, end - start));
    start = end + 1U;
  }

  // Appends i_text padded with spaces to i_width, on the left or the right.
  const auto padded = [](std::string& o_out, const std::string_view i_text,
                         const size_t i_width, const bool i_left) {
    const size_t pad = i_width > i_text.size() ? i_width - i_text.size() : 0U;
    if (i_left) {
      o_out.append(pad, ' ');
    }
    o_out += i_text;
    if (!i_left) {
      o_out.append(pad, ' ');
    }
  };
  std::string& out = o_worker.rebuilt;
  out.clear();
  for (uint32_t line = 0U; line < columns.lineCount; ++line) {
    const uint8_t level = columns.levels[line];
    if (level != iv::logcat::LOG_LEVEL_UNKNOWN && i_layout == LAYOUT_SHOWN) {
      // "MM-DD HH:MM:SS.mmm PID TID L TAG message", as the table shows it.
      out += columns.date;
      out += ' ';
      appendClock(out, columns.time[line]);
      out += ' ';
      out += columns.pids[columns.pid[line]];
      out += ' ';
      out += columns.tids[columns.tid[line]];
      out += ' ';
      out += LEVEL_LETTERS[level];
      out += ' ';
      out += columns.tags[columns.tag[line]];
      out += ' ';
    } else if (level != iv::logcat::LOG_LEVEL_UNKNOWN) {
      // "MM-DD HH:MM:SS.mmm  PID  TID L TAG     : message", as logcat writes
      // it.
      out += columns.date;
      out += ' ';
      appendClock(out, columns.time[line]);
      out += ' ';
      padded(out, columns.pids[columns.pid[line]], 5U, true);
      out += ' ';
      padded(out, columns.tids[columns.tid[line]], 5U, true);
      out += ' ';
      out += LEVEL_LETTERS[level];
      out += ' ';
      padded(out, columns.tags[columns.tag[line]], 8U, false);
      out += ": ";
    }
    out += o_worker.messages[line];
    out += '\n';
  }
}

// --- the run -------------------------------------------------------------

template <class Work>
double medianSeconds(const uint32_t i_repeat, const Work& i_work) {
  std::vector<double> seconds;
  for (uint32_t run = 0U; run < i_repeat; ++run) {
    const auto began = std::chrono::steady_clock::now();
    i_work();
    seconds.push_back(
        std::chrono::duration<double>(std::chrono::steady_clock::now() - began)
            .count());
  }
  std::ranges::sort(seconds);
  return seconds[seconds.size() / 2U];
}

// How many lines come back with other fields than they went in with.
uint64_t wrongLines(const std::vector<Block>& i_blocks,
                    const std::vector<std::vector<LogLine>>& i_parsed,
                    const std::vector<StoredBlock>& i_stored,
                    Worker& o_worker) {
  uint64_t wrong = 0U;
  for (size_t index = 0U; index < i_blocks.size(); ++index) {
    decodeLines(i_stored[index], o_worker);
    std::istringstream rebuilt(o_worker.rebuilt);
    std::string text;
    uint64_t offset = o_worker.columns.startOffset;
    for (size_t line = 0U; line < i_parsed[index].size(); ++line) {
      std::getline(rebuilt, text);
      const LogLine back = LogLineParser::read(text);
      const LogLine& was = i_parsed[index][line];
      const bool same = back.date == was.date &&
                        back.clockTime == was.clockTime &&
                        back.pid == was.pid && back.tid == was.tid &&
                        back.level == was.level && back.tag == was.tag &&
                        back.message == was.message &&
                        offset == i_blocks[index].lines[line].offset;
      wrong += same ? 0U : 1U;
      offset += o_worker.columns.length[line];
    }
  }
  return wrong;
}

// --- search ----------------------------------------------------------------

// Searches each pattern three ways, and compares the hits of the first two:
// - the lines as written, as the engine searches today (the text is in memory
//   here, so this leaves out the disk);
// - the lines rebuilt from the cache, decoding included;
// - the messages frame alone, which needs no rebuilding.
void compareSearches(const std::vector<Block>& i_blocks,
                     const std::vector<StoredBlock>& i_stored,
                     const std::vector<iv::logcat::TextMatch>& i_queries,
                     const double i_mib, const uint32_t i_repeat,
                     Worker& o_worker) {
  std::println(
      "\nsearch: hits in the lines as written / rebuilt as written / rows "
      "as shown / messages, and MiB/s of log for each");
  for (const iv::logcat::TextMatch& query : i_queries) {
    const auto matcher = iv::logcat::TextMatcher::create(std::span(&query, 1U));
    if (!matcher) {
      std::println("'{}': not a valid pattern", query.pattern);
      continue;
    }
    std::vector<uint8_t> written;
    const double writtenSeconds = medianSeconds(i_repeat, [&] {
      written.clear();
      for (const Block& block : i_blocks) {
        for (const SourceLine& line : block.lines) {
          written.push_back(matcher->matchesAny(line.text) ? 1U : 0U);
        }
      }
    });
    std::vector<uint8_t> rebuilt;
    const std::vector<std::string>
        rebuiltLines;  // kept only to show differences
    const double rebuiltSeconds = medianSeconds(i_repeat, [&] {
      rebuilt.clear();
      for (const StoredBlock& block : i_stored) {
        decodeLines(block, o_worker);
        const std::string_view text = o_worker.rebuilt;
        size_t start = 0U;
        while (start < text.size()) {
          const size_t end = text.find('\n', start);
          rebuilt.push_back(
              matcher->matchesAny(text.substr(start, end - start)) ? 1U : 0U);
          start = end + 1U;
        }
      }
    });
    uint64_t shownHits = 0U;
    const double shownSeconds = medianSeconds(i_repeat, [&] {
      shownHits = 0U;
      for (const StoredBlock& block : i_stored) {
        decodeLines(block, o_worker, LAYOUT_SHOWN);
        const std::string_view text = o_worker.rebuilt;
        size_t start = 0U;
        while (start < text.size()) {
          const size_t end = text.find('\n', start);
          shownHits +=
              matcher->matchesAny(text.substr(start, end - start)) ? 1U : 0U;
          start = end + 1U;
        }
      }
    });
    uint64_t messageHits = 0U;
    const double messageSeconds = medianSeconds(i_repeat, [&] {
      messageHits = 0U;
      for (const StoredBlock& block : i_stored) {
        const std::span<const std::byte> raw = inflate(block, 2U, o_worker);
        const std::string_view text(reinterpret_cast<const char*>(raw.data()),
                                    raw.size());
        size_t start = 0U;
        while (start <= text.size()) {
          const size_t end = std::min(text.find('\n', start), text.size());
          messageHits +=
              matcher->matchesAny(text.substr(start, end - start)) ? 1U : 0U;
          start = end + 1U;
        }
      }
    });

    // Where the two disagree, and one example of each way.
    uint64_t onlyWritten = 0U;
    uint64_t onlyRebuilt = 0U;
    std::optional<size_t> example;
    const size_t count = std::min(written.size(), rebuilt.size());
    for (size_t index = 0U; index < count; ++index) {
      if (written[index] != rebuilt[index]) {
        (written[index] != 0U ? onlyWritten : onlyRebuilt) += 1U;
        example = example.value_or(index);
      }
    }
    const auto hits = [](const std::vector<uint8_t>& i_found) {
      return std::ranges::count(i_found, uint8_t{1U});
    };
    std::println(
        "{:<40} {:>7} / {:>7} / {:>7} / {:>7}   {:6.0f} / {:6.0f} / {:6.0f} / "
        "{:6.0f}   differ: {} only as written, {} only rebuilt",
        std::format("'{}'{}", query.pattern, query.ignoreCase ? " (i)" : ""),
        hits(written), hits(rebuilt), shownHits, messageHits,
        i_mib / writtenSeconds, i_mib / rebuiltSeconds, i_mib / shownSeconds,
        i_mib / messageSeconds, onlyWritten, onlyRebuilt);
    if (example) {
      // The line as written, and as rebuilt.
      size_t index = *example;
      for (size_t block = 0U; block < i_blocks.size(); ++block) {
        if (index < i_blocks[block].lines.size()) {
          decodeLines(i_stored[block], o_worker);
          std::istringstream lines(o_worker.rebuilt);
          std::string line;
          for (size_t skip = 0U; skip <= index; ++skip) {
            std::getline(lines, line);
          }
          std::println("    written: '{}'", i_blocks[block].lines[index].text);
          std::println("    rebuilt: '{}'", line);
          break;
        }
        index -= i_blocks[block].lines.size();
      }
    }
  }
}

// Patterns of each kind: on the message, on fields, across fields, and on the
// spacing between them.
std::vector<iv::logcat::TextMatch> defaultQueries() {
  return {
      {"error", true},
      {"ActivityManager", false},
      {"Exception", false},
      {" E [A-Za-z]+", false},
      {"^\\d\\d-\\d\\d \\d\\d:\\d\\d:\\d\\d\\.\\d\\d\\d +1000 ", false},
      {"[A-Za-z]+ +: ", false},
      {"   ", false},
      {": $", false},
  };
}

int run(const uint32_t i_repeat, const std::vector<std::string>& i_paths,
        const std::vector<iv::logcat::TextMatch>& i_queries) {
  std::vector<std::string> files;
  std::vector<Block> blocks;
  for (const std::string& path : i_paths) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
      std::println(stderr, "cannot read {}", path);
      return EXIT_FAILURE;
    }
    files.emplace_back(std::istreambuf_iterator<char>(in),
                       std::istreambuf_iterator<char>());
  }
  uint64_t lineCount = 0U;
  uint64_t textBytes = 0U;
  for (const std::string& file : files) {
    const std::vector<Block> more = blocksOf(linesOf(file));
    blocks.insert(blocks.end(), more.begin(), more.end());
    textBytes += file.size();
  }
  for (const Block& block : blocks) {
    lineCount += block.lines.size();
  }
  const double mib = static_cast<double>(textBytes) / MIB;

  Worker worker;
  std::vector<std::vector<LogLine>> parsed(blocks.size());
  const double parseSeconds = medianSeconds(i_repeat, [&] {
    for (size_t index = 0U; index < blocks.size(); ++index) {
      parsed[index].clear();
      for (const SourceLine& line : blocks[index].lines) {
        parsed[index].push_back(LogLineParser::read(line.text));
      }
    }
  });
  std::vector<StoredBlock> stored(blocks.size());
  const double encodeSeconds = medianSeconds(i_repeat, [&] {
    for (size_t index = 0U; index < blocks.size(); ++index) {
      stored[index] = encode(blocks[index], parsed[index], worker);
    }
  });
  uint64_t warnings = 0U;  // keeps the decoding from being optimised away
  const double columnSeconds = medianSeconds(i_repeat, [&] {
    for (const StoredBlock& block : stored) {
      decodeColumns(block, worker);
      warnings += static_cast<uint64_t>(std::ranges::count_if(
          worker.columns.levels, [](const uint8_t i_level) {
            return i_level >= iv::logcat::LOG_LEVEL_WARNING;
          }));
    }
  });
  uint64_t rebuiltBytes = 0U;
  const double lineSeconds = medianSeconds(i_repeat, [&] {
    for (const StoredBlock& block : stored) {
      decodeLines(block, worker);
      rebuiltBytes += worker.rebuilt.size();
    }
  });

  std::array<uint64_t, 3U> frameBytes{};
  uint64_t plainBytes = 0U;
  for (size_t index = 0U; index < blocks.size(); ++index) {
    for (size_t frame = 0U; frame < 3U; ++frame) {
      frameBytes[frame] += stored[index].frames[frame].size();
    }
    // The block's text compressed whole, to compare with.
    const SourceLine& first = blocks[index].lines.front();
    const char* const begin = first.text.data();
    std::vector<std::byte> plain(ZSTD_compressBound(blocks[index].bytes));
    plainBytes +=
        ZSTD_compressCCtx(worker.compress, plain.data(), plain.size(), begin,
                          static_cast<size_t>(blocks[index].bytes), ZSTD_LEVEL);
  }
  const uint64_t stored3 = frameBytes[0] + frameBytes[1] + frameBytes[2];
  const auto ratio = [textBytes](const uint64_t i_bytes) {
    return static_cast<double>(textBytes) / static_cast<double>(i_bytes);
  };
  const auto speed = [mib](const double i_seconds) { return mib / i_seconds; };

  std::println("zstd {}, level {}, {} repeat(s), one thread",
               ZSTD_versionString(), ZSTD_LEVEL, i_repeat);
  std::println(
      "text           {:.2f} MiB, {} lines, {} blocks of {:.0f} KiB on average",
      mib, lineCount, blocks.size(),
      mib * 1024.0 / static_cast<double>(blocks.size()));
  std::println("stored         {} bytes, ratio 1:{:.2f}", stored3,
               ratio(stored3));
  std::println("  meta         {} bytes", frameBytes[0]);
  std::println("  columns      {} bytes", frameBytes[1]);
  std::println("  messages     {} bytes", frameBytes[2]);
  std::println("text in zstd   {} bytes, ratio 1:{:.2f}  (for comparison)",
               plainBytes, ratio(plainBytes));
  std::println("parse          {:8.1f} MiB/s", speed(parseSeconds));
  std::println(
      "encode         {:8.1f} MiB/s  (columns and compression, parse not "
      "included)",
      speed(encodeSeconds));
  std::println(
      "parse+encode   {:8.1f} MiB/s  (building the cache, without the disk)",
      mib / (parseSeconds + encodeSeconds));
  std::println(
      "decode columns {:8.1f} MiB/s  (what a filter on level, PID, TID or tag "
      "reads)",
      speed(columnSeconds));
  std::println("decode lines   {:8.1f} MiB/s  (every line rebuilt as text)",
               speed(lineSeconds));
  std::println("round trip     {} of {} lines differ",
               wrongLines(blocks, parsed, stored, worker), lineCount);
  uint64_t exact = 0U;
  for (size_t index = 0U; index < blocks.size(); ++index) {
    decodeLines(stored[index], worker);
    std::istringstream rebuilt(worker.rebuilt);
    std::string text;
    for (const SourceLine& line : blocks[index].lines) {
      std::getline(rebuilt, text);
      exact += text == line.text ? 1U : 0U;
    }
  }
  std::println("exact text     {} of {} lines rebuilt byte for byte", exact,
               lineCount);
  compareSearches(blocks, stored, i_queries, mib, i_repeat, worker);
  return warnings + rebuiltBytes > 0U ? EXIT_SUCCESS : EXIT_FAILURE;
}

}  // namespace

int runMain(const int i_argc, const char* const i_argv[]) {
  uint32_t repeat = 5U;
  std::vector<std::string> paths;
  std::vector<iv::logcat::TextMatch> queries;
  for (int index = 1; index < i_argc; ++index) {
    const std::string_view argument = i_argv[index];
    if (argument == "--repeat" && index + 1 < i_argc) {
      repeat = static_cast<uint32_t>(
          std::max(1L, std::strtol(i_argv[++index], nullptr, 10)));
    } else if ((argument == "--search" || argument == "--search-i") &&
               index + 1 < i_argc) {
      queries.push_back({i_argv[++index], argument == "--search-i"});
    } else {
      paths.emplace_back(argument);
    }
  }
  if (paths.empty()) {
    std::fputs(
        "usage: iv_cache_proto [--repeat N] [--search[-i] PATTERN]... "
        "FILE...\n",
        stderr);
    return EXIT_FAILURE;
  }
  return run(repeat, paths, queries.empty() ? defaultQueries() : queries);
}

int main(const int argc, const char* const argv[]) {
  try {
    return runMain(argc, argv);
  } catch (const std::exception& error) {
    std::fputs(error.what(), stderr);
  } catch (...) {
    std::fputs("unknown error", stderr);
  }
  return EXIT_FAILURE;
}
