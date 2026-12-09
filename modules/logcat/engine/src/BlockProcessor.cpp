#include "BlockProcessor.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "iv/logcat/core/LineBits.h"
#include "iv/logcat/core/LogLineParser.h"
#include "iv/logcat/core/LogcatLine.h"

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

// As takeLine, but also without the '\r' that ends lines of Windows files.
std::string_view takeText(std::string_view& o_rest) {
  std::string_view line = takeLine(o_rest);
  if (line.ends_with('\r')) {
    line.remove_suffix(1U);
  }
  return line;
}

}  // namespace

LayeredBlock BlockProcessor::index(const BlockPosition& i_position,
                                   const std::span<const std::byte> i_bytes) {
  LayeredBlock block;
  block.position = i_position;
  block.byteCount = i_bytes.size();
  auto lines = std::make_shared<LineIndex>();
  lines->feed(i_bytes);
  block.lines = std::move(lines);
  return block;
}

LayeredBlock BlockProcessor::index(const BlockPosition& i_position,
                                   const DecodedBlock& i_decoded) {
  return index(i_position, std::span<const uint32_t>(i_decoded.lengths));
}

LayeredBlock BlockProcessor::index(const BlockPosition& i_position,
                                   const std::span<const uint32_t> i_lengths) {
  LayeredBlock block;
  block.position = i_position;
  auto lines = std::make_shared<LineIndex>(LineIndex::fromLengths(i_lengths));
  for (const uint32_t length : i_lengths) {
    block.byteCount += length;
  }
  block.lines = std::move(lines);
  return block;
}

void BlockProcessor::parse(const std::span<const std::byte> i_bytes,
                           std::vector<LogLine>& o_lines,
                           std::vector<uint32_t>& o_lengths) {
  o_lines.clear();
  o_lengths.clear();
  std::string_view rest = asText(i_bytes);
  while (!rest.empty()) {
    const size_t before = rest.size();
    o_lines.push_back(LogLineParser::read(takeLine(rest)));
    o_lengths.push_back(static_cast<uint32_t>(before - rest.size()));
  }
}

DecodePart BlockProcessor::partFor(const LayerSet& i_layers,
                                   const Layer i_from) {
  for (uint8_t layer = i_from; layer < LAYER_MAX; ++layer) {
    for (const Filter& filter : i_layers.filters[layer]) {
      if (filter.enabled && filter.kind != FILTER_KIND_COLOR &&
          (filter.when.message || filter.when.line)) {
        return DECODE_ALL;
      }
    }
  }
  return DECODE_COLUMNS;
}

ColumnParts BlockProcessor::columnPartsFor(const LayerSet& i_layers,
                                           const Layer i_from) {
  ColumnSet needs;
  for (uint8_t layer = i_from; layer < LAYER_MAX; ++layer) {
    for (const Filter& filter : i_layers.filters[layer]) {
      if (!filter.enabled || filter.kind == FILTER_KIND_COLOR) {
        continue;
      }
      const Predicate& when = filter.when;
      ColumnSet one;
      one.fields = {when.pid.has_value(), when.tid.has_value(),
                    when.tag.has_value()};
      one.messages = when.message.has_value();
      if (when.line) {
        // The row as shown is made of every field.
        one.fields = {true, true, true};
        one.messages = true;
        one.clocks = true;
      }
      needs.add(one);
    }
  }
  ColumnParts parts;
  parts.fields = needs.fields;
  parts.messages = needs.messages;
  parts.clocks = needs.clocks;
  return parts;
}

bool BlockProcessor::passesNothingByLevels(
    const std::span<const Filter> i_layer, const uint8_t i_blockLevels) {
  bool anyPositive = false;
  for (const Filter& filter : i_layer) {
    if (!filter.enabled || filter.kind != FILTER_KIND_POSITIVE) {
      continue;  // only a positive filter can let a line through
    }
    anyPositive = true;
    // A filter on no level, or on one the block has, may match a line.
    if (filter.when.levels == 0U ||
        (filter.when.levels & i_blockLevels) != 0U) {
      return false;
    }
  }
  return anyPositive;
}

void BlockProcessor::excludeByLevels(const LayerSet& i_layers,
                                     const BlockRecord& i_record,
                                     LayerRules& io_rules) {
  for (uint8_t layer = 0U; layer < LAYER_MAX; ++layer) {
    if (passesNothingByLevels(i_layers.filters[layer], i_record.levels)) {
      io_rules[layer].covers = false;
    }
  }
}

LayerRules BlockProcessor::rulesOf(const LayerSet& i_layers,
                                   const uint64_t i_block) {
  LayerRules rules;
  for (uint8_t layer = 0U; layer < LAYER_MAX; ++layer) {
    rules[layer].covers =
        LayerSets::covers(i_layers, static_cast<Layer>(layer), i_block);
    // Only filters that are on and not color ones can change what passes.
    rules[layer].isEmpty = std::ranges::none_of(
        i_layers.filters[layer], [](const Filter& i_filter) {
          return i_filter.enabled && i_filter.kind != FILTER_KIND_COLOR;
        });
  }
  return rules;
}

std::expected<void, FilterError> BlockProcessor::compile(
    const LayerSet& i_layers, const Layer i_from, ReadBuffer& o_buffer,
    LayerRules& o_rules) {
  for (uint8_t layer = i_from; layer < LAYER_MAX; ++layer) {
    LayerRule& rule = o_rules[layer];
    if (!rule.covers || rule.isEmpty) {
      continue;
    }
    auto& compiled = o_buffer.layers[layer];
    if (!compiled || compiled->version != i_layers.versions[layer]) {
      auto evaluator = FilterEvaluator::create(i_layers.filters[layer]);
      if (!evaluator) {
        return std::unexpected(std::move(evaluator.error()));
      }
      compiled.emplace(ReadBuffer::CompiledLayer{i_layers.versions[layer],
                                                 std::move(*evaluator)});
    }
    rule.evaluator = &compiled->evaluator;
  }
  return {};
}

bool BlockProcessor::needsBytes(const LayeredBlock& i_block, const Layer i_from,
                                const LayerRules& i_rules) {
  if (i_from > LAYER_FILTERS && i_block.counts[i_from - 1U] == 0U) {
    return false;  // no line is left to evaluate
  }
  for (uint8_t layer = i_from; layer < LAYER_MAX; ++layer) {
    if (!i_rules[layer].covers) {
      return false;  // this layer and those above it have no bits set
    }
    // The first layer has no bits below it to share, so it is always computed.
    if (layer == LAYER_FILTERS || !i_rules[layer].isEmpty) {
      return true;
    }
  }
  return false;
}

BlockProcessor::Evaluation BlockProcessor::begin(
    const LayeredBlock& i_block, const Layer i_from, const LayerRules& i_rules,
    const std::array<uint64_t, LAYER_MAX>& i_versions) {
  Evaluation evaluation;
  evaluation.block = i_block;
  evaluation.block.versions = i_versions;
  evaluation.lineCount = i_block.lines->lineCount();
  evaluation.read = needsBytes(i_block, i_from, i_rules);

  // The layers that get bits of their own, and the first that has none set.
  BlockBits none;
  for (uint8_t layer = i_from; layer < LAYER_MAX; ++layer) {
    const LayerRule& rule = i_rules[layer];
    if (evaluation.firstNone == LAYER_MAX && !rule.covers) {
      evaluation.firstNone = layer;
      none = std::make_shared<const std::vector<uint64_t>>(
          LineBits::create(evaluation.lineCount));
    }
    if (evaluation.firstNone <= layer) {
      evaluation.block.passed[layer] = none;
    } else if (evaluation.read && (layer == LAYER_FILTERS || !rule.isEmpty)) {
      evaluation.own[layer] = std::make_shared<std::vector<uint64_t>>(
          LineBits::create(evaluation.lineCount));
    }
  }
  return evaluation;
}

LayeredBlock BlockProcessor::end(Evaluation&& i_evaluation,
                                 const Layer i_from) {
  LayeredBlock block = std::move(i_evaluation.block);
  // The layers with no bits of their own share those below them, which are
  // known now.
  for (uint8_t layer = i_from; layer < LAYER_MAX; ++layer) {
    if (i_evaluation.own[layer]) {
      block.passed[layer] = std::move(i_evaluation.own[layer]);
      block.counts[layer] = LineBits::count(*block.passed[layer]);
    } else if (i_evaluation.firstNone <= layer) {
      block.counts[layer] = 0U;
    } else {
      block.passed[layer] = block.passed[layer - 1U];
      block.counts[layer] = block.counts[layer - 1U];
    }
  }
  return block;
}

template <class Next>
LayeredBlock BlockProcessor::evaluateLines(
    const LayeredBlock& i_block, const Layer i_from, const LayerRules& i_rules,
    const std::array<uint64_t, LAYER_MAX>& i_versions, Next i_next) {
  Evaluation evaluation = begin(i_block, i_from, i_rules, i_versions);
  if (evaluation.read) {
    // Only the lines that passed the layer below are looked at.
    const BlockBits& below =
        i_from > LAYER_FILTERS ? i_block.passed[i_from - 1U] : BlockBits{};
    for (uint64_t line = 0U; line < evaluation.lineCount; ++line) {
      const bool wanted = !below || LineBits::test(*below, line);
      const std::optional<LogLine> parsed = i_next(wanted);
      if (!parsed) {
        break;  // no more lines
      }
      if (!wanted) {
        continue;
      }
      // Every line counts. One that is not logcat has only a message, so only
      // conditions on the message, or on the whole line, can match it.
      for (uint8_t layer = i_from; layer < evaluation.firstNone; ++layer) {
        if (!evaluation.own[layer]) {
          continue;  // it shares the bits of the layer below
        }
        FilterEvaluator* const evaluator = i_rules[layer].evaluator;
        if (evaluator != nullptr && !evaluator->isVisible(*parsed)) {
          break;
        }
        LineBits::set(*evaluation.own[layer], line);
      }
    }
  }
  return end(std::move(evaluation), i_from);
}

std::expected<LayeredBlock, base::Error> BlockProcessor::evaluate(
    const LayeredBlock& i_block, const ColumnSource& i_columns,
    const Layer i_from, const LayerRules& i_rules,
    const std::array<uint64_t, LAYER_MAX>& i_versions) {
  Evaluation evaluation = begin(i_block, i_from, i_rules, i_versions);
  if (evaluation.read) {
    // Each layer looks only at the lines that passed those below it, as above.
    const BlockBits below =
        i_from > LAYER_FILTERS ? i_block.passed[i_from - 1U] : BlockBits{};
    std::span<const uint64_t> alive;
    if (below) {
      alive = *below;
    }
    const uint64_t lines =
        std::min<uint64_t>(i_columns.columnLineCount(), evaluation.lineCount);
    for (uint8_t layer = i_from; layer < evaluation.firstNone; ++layer) {
      std::vector<uint64_t>* const bits = evaluation.own[layer].get();
      if (bits == nullptr) {
        continue;  // it shares the bits of the layer below
      }
      FilterEvaluator* const evaluator = i_rules[layer].evaluator;
      if (evaluator == nullptr) {
        // The layer lets every line through that it is asked about.
        for (uint64_t line = 0U; line < lines; ++line) {
          if (alive.empty() || LineBits::test(alive, line)) {
            LineBits::set(*bits, line);
          }
        }
      } else if (auto done = evaluator->evaluate(i_columns, alive, *bits);
                 !done) {
        return std::unexpected(std::move(done.error()));
      }
      alive = *bits;
    }
  }
  return end(std::move(evaluation), i_from);
}

LayeredBlock BlockProcessor::evaluate(
    const LayeredBlock& i_block, const std::span<const std::byte> i_bytes,
    const Layer i_from, const LayerRules& i_rules,
    const std::array<uint64_t, LAYER_MAX>& i_versions) {
  std::string_view rest = asText(i_bytes);
  return evaluateLines(i_block, i_from, i_rules, i_versions,
                       [&rest](const bool i_wanted) -> std::optional<LogLine> {
                         if (rest.empty()) {
                           return std::nullopt;
                         }
                         const std::string_view text = takeLine(rest);
                         return i_wanted ? LogLineParser::read(text)
                                         : LogLine{};
                       });
}

LayeredBlock BlockProcessor::evaluate(
    const LayeredBlock& i_block, const std::span<const LogLine> i_lines,
    const Layer i_from, const LayerRules& i_rules,
    const std::array<uint64_t, LAYER_MAX>& i_versions) {
  size_t next = 0U;
  return evaluateLines(i_block, i_from, i_rules, i_versions,
                       [&i_lines, &next](const bool) -> std::optional<LogLine> {
                         if (next == i_lines.size()) {
                           return std::nullopt;
                         }
                         return i_lines[next++];
                       });
}

std::expected<void, base::Error> BlockProcessor::readExactly(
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

std::expected<std::vector<Row>, base::Error> BlockProcessor::readRows(
    ports::ByteSource& i_source, const FilteredBlock& i_block,
    const std::span<const uint64_t> i_lines) {
  std::vector<Row> rows;
  rows.reserve(i_lines.size());

  std::vector<std::byte> group;
  std::optional<uint64_t> groupOffset;  // the group now held, if any
  for (const uint64_t line : i_lines) {
    const std::optional<LineLocation> location = i_block.lines->locate(line);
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
    const std::string_view text = takeText(rest);
    // Every line is a row: one that is not logcat has only a message.
    const LogLine parsed = LogLineParser::read(text);
    // Where a field of the line is in it. An empty field of a logcat line is
    // still at its place; one a line that is not logcat does not have points
    // nowhere, and is the empty range at the start.
    const auto rangeOf = [&text](const std::string_view i_field) {
      if (i_field.data() == nullptr) {
        return TextRange{};
      }
      return TextRange{static_cast<uint32_t>(i_field.data() - text.data()),
                       static_cast<uint32_t>(i_field.size())};
    };
    // The line number across files is not known here, so it is left out.
    rows.push_back(Row{
        .id = {i_block.position.fileIndex, i_block.position.firstLine + line},
        .line = std::string(text),
        .date = rangeOf(parsed.date),
        .clockTime = rangeOf(parsed.clockTime),
        .pid = rangeOf(parsed.pid),
        .tid = rangeOf(parsed.tid),
        .levelText = rangeOf(parsed.levelText),
        .tag = rangeOf(parsed.tag),
        .message = rangeOf(parsed.message),
        .level = parsed.level});
  }
  return rows;
}

std::vector<Row> BlockProcessor::rowsOf(
    const DecodedBlock& i_decoded, const FilteredBlock& i_block,
    const std::span<const uint64_t> i_lines) {
  std::vector<Row> rows;
  rows.reserve(i_lines.size());
  for (const uint64_t line : i_lines) {
    if (line >= i_decoded.lines.size()) {
      continue;
    }
    Row row;
    row.id = {i_block.position.fileIndex, i_block.position.firstLine + line};
    LogcatLine::build(i_decoded.lines[static_cast<size_t>(line)], row.line);
    // The rebuilt line reads back as the same fields, so the ranges are found
    // as for a line of text.
    const LogLine parsed = LogLineParser::read(row.line);
    const std::string_view text = row.line;
    const auto rangeOf = [&text](const std::string_view i_field) {
      if (i_field.data() == nullptr) {
        return TextRange{};
      }
      return TextRange{static_cast<uint32_t>(i_field.data() - text.data()),
                       static_cast<uint32_t>(i_field.size())};
    };
    row.date = rangeOf(parsed.date);
    row.clockTime = rangeOf(parsed.clockTime);
    row.pid = rangeOf(parsed.pid);
    row.tid = rangeOf(parsed.tid);
    row.levelText = rangeOf(parsed.levelText);
    row.tag = rangeOf(parsed.tag);
    row.message = rangeOf(parsed.message);
    row.level = parsed.level;
    rows.push_back(std::move(row));
  }
  return rows;
}

}  // namespace iv::logcat
