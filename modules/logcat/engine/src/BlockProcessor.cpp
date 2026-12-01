#include "iv/logcat/engine/BlockProcessor.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>

#include "iv/logcat/core/LineBits.h"
#include "iv/logcat/core/LogLineParser.h"

namespace iv::logcat {
namespace {

std::string_view asText(const std::span<const std::byte> i_bytes) {
  return {reinterpret_cast<const char*>(i_bytes.data()), i_bytes.size()};
}

// Removes the first line of o_rest and returns it, without its '\n'.
std::string_view takeLine(std::string_view& o_rest) {
  const size_t newline = o_rest.find('\n');
  const std::string_view line = o_rest.substr(0, newline);
  o_rest.remove_prefix(newline == std::string_view::npos ? o_rest.size()
                                                         : newline + 1U);
  return line;
}

// Fills o_buffer from i_offset, or fails.
std::expected<void, base::Error> readExactly(
    ports::ByteSource& i_source, const uint64_t i_offset,
    const std::span<std::byte> o_buffer) {
  size_t filled = 0U;
  while (filled < o_buffer.size()) {
    const auto readCount =
        i_source.read(i_offset + filled, o_buffer.subspan(filled));
    if (!readCount) {
      return std::unexpected(readCount.error());
    }
    if (*readCount == 0U) {
      return std::unexpected(base::Error{
          base::ERROR_CODE_IO, "file is shorter than when it was loaded"});
    }
    filled += *readCount;
  }
  return {};
}

}  // namespace

FilteredBlock BlockProcessor::filterBlock(
    const BlockPosition& i_position, const std::span<const std::byte> i_bytes,
    FilterEvaluator& o_filters) {
  FilteredBlock block;
  block.position = i_position;
  block.byteCount = i_bytes.size();
  block.lines.feed(i_bytes);
  block.visibleBits = LineBits::create(block.lines.lineCount());

  std::string_view rest = asText(i_bytes);
  for (uint64_t line = 0U; !rest.empty(); ++line) {
    const std::optional<LogLine> parsed = LogLineParser::parse(takeLine(rest));
    if (parsed && o_filters.isVisible(*parsed)) {
      LineBits::set(block.visibleBits, line);
    }
  }
  return block;
}

std::expected<std::vector<Row>, base::Error> BlockProcessor::readRows(
    ports::ByteSource& i_source, const FilteredBlock& i_block,
    const std::span<const uint64_t> i_lines, FilterEvaluator& o_filters) {
  std::vector<Row> rows;
  rows.reserve(i_lines.size());

  std::vector<std::byte> group;
  std::optional<uint64_t> groupOffset;  // the group now held, if any
  for (const uint64_t line : i_lines) {
    const std::optional<LineLocation> location = i_block.lines.locate(line);
    if (!location) {
      continue;
    }
    if (groupOffset != location->offset) {
      group.resize(static_cast<size_t>(location->endOffset - location->offset));
      const auto read = readExactly(
          i_source, i_block.position.offset + location->offset, group);
      if (!read) {
        return std::unexpected(read.error());
      }
      groupOffset = location->offset;
    }

    std::string_view rest = asText(group);
    for (uint32_t skipped = 0U; skipped < location->skipCount; ++skipped) {
      takeLine(rest);
    }
    std::string_view text = takeLine(rest);
    // Files written on Windows end their lines with "\r\n".
    if (text.ends_with('\r')) {
      text.remove_suffix(1U);
    }
    const std::optional<LogLine> parsed = LogLineParser::parse(text);
    if (!parsed) {
      continue;
    }
    // Where a field of the parsed line is in it.
    const auto rangeOf = [&text](const std::string_view i_field) {
      return TextRange{static_cast<uint32_t>(i_field.data() - text.data()),
                       static_cast<uint32_t>(i_field.size())};
    };
    // The line number across files is not known here, so it is left out.
    rows.push_back(Row{
        .id = {i_block.position.fileIndex, i_block.position.firstLine + line},
        .line = std::string(text),
        .time = rangeOf(parsed->time),
        .pid = rangeOf(parsed->pid),
        .tid = rangeOf(parsed->tid),
        .levelText = rangeOf(parsed->levelText),
        .tag = rangeOf(parsed->tag),
        .message = rangeOf(parsed->message),
        .level = parsed->level,
        .matchingFilters = o_filters.matchingFilters(*parsed)});
  }
  return rows;
}

}  // namespace iv::logcat
