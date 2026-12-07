#include "BlockProcessor.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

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

LayeredBlock BlockProcessor::evaluate(
    const LayeredBlock& i_block, const std::span<const std::byte> i_bytes,
    const Layer i_from, const LayerRules& i_rules,
    const std::array<uint64_t, LAYER_MAX>& i_versions) {
  LayeredBlock block = i_block;
  block.versions = i_versions;
  const uint64_t lineCount = i_block.lines->lineCount();
  const bool read = needsBytes(i_block, i_from, i_rules);

  // The layers that get bits of their own, and the first that has none set.
  std::array<std::shared_ptr<std::vector<uint64_t>>, LAYER_MAX> own;
  BlockBits none;
  uint8_t firstNone = LAYER_MAX;
  for (uint8_t layer = i_from; layer < LAYER_MAX; ++layer) {
    const LayerRule& rule = i_rules[layer];
    if (firstNone == LAYER_MAX && !rule.covers) {
      firstNone = layer;
      none = std::make_shared<const std::vector<uint64_t>>(
          LineBits::create(lineCount));
    }
    if (firstNone <= layer) {
      block.passed[layer] = none;
    } else if (read && (layer == LAYER_FILTERS || !rule.isEmpty)) {
      own[layer] =
          std::make_shared<std::vector<uint64_t>>(LineBits::create(lineCount));
    }
  }

  if (read) {
    // Only the lines that passed the layer below are looked at.
    const BlockBits& below =
        i_from > LAYER_FILTERS ? i_block.passed[i_from - 1U] : BlockBits{};
    std::string_view rest = asText(i_bytes);
    for (uint64_t line = 0U; line < lineCount && !rest.empty(); ++line) {
      const std::string_view text = takeLine(rest);
      if (below && !LineBits::test(*below, line)) {
        continue;
      }
      // Every line counts. One that is not logcat has only a message, so only
      // conditions on the message, or on the whole line, can match it.
      const LogLine parsed = LogLineParser::read(text);
      for (uint8_t layer = i_from; layer < firstNone; ++layer) {
        if (!own[layer]) {
          continue;  // it shares the bits of the layer below
        }
        FilterEvaluator* const evaluator = i_rules[layer].evaluator;
        if (evaluator != nullptr && !evaluator->isVisible(parsed)) {
          break;
        }
        LineBits::set(*own[layer], line);
      }
    }
  }

  // The layers with no bits of their own share those below them, which are
  // known now.
  for (uint8_t layer = i_from; layer < LAYER_MAX; ++layer) {
    if (own[layer]) {
      block.passed[layer] = std::move(own[layer]);
      block.counts[layer] = LineBits::count(*block.passed[layer]);
    } else if (firstNone <= layer) {
      block.counts[layer] = 0U;
    } else {
      block.passed[layer] = block.passed[layer - 1U];
      block.counts[layer] = block.counts[layer - 1U];
    }
  }
  return block;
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

}  // namespace iv::logcat
