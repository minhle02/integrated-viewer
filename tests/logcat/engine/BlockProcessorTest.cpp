#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "BlockProcessor.h"
#include "LayeredText.h"
#include "MemoryByteSource.h"
#include "iv/logcat/api/RowText.h"
#include "iv/logcat/core/LineBits.h"

namespace iv::logcat {
namespace {

std::string logLine(const uint32_t i_number) {
  return std::format("11-29 09:21:04.103  {:4}  1356 I Tag     : message {}\n",
                     i_number, i_number);
}

// What the log panel keeps of the text, with no filters.
FilteredBlock filterText(const BlockPosition& i_position,
                         const std::string_view i_text) {
  return filteredBlockOf(i_position, i_text);
}

Filter filterOf(const FilterId i_id, const FilterKind i_kind,
                const Predicate& i_when) {
  return Filter{i_id, i_kind, true, i_when};
}

Predicate messageIs(const std::string& i_pattern) {
  Predicate when;
  when.message = TextMatch{i_pattern, false};
  return when;
}

Predicate lineIs(const std::string& i_pattern) {
  Predicate when;
  when.line = TextMatch{i_pattern, false};
  return when;
}

// The lines of a block that pass a layer.
std::vector<uint64_t> linesOf(const LayeredBlock& i_block,
                              const Layer i_layer) {
  std::vector<uint64_t> lines;
  for (uint64_t line = 0U; line < i_block.lines->lineCount(); ++line) {
    if (LineBits::test(*i_block.passed[i_layer], line)) {
      lines.push_back(line);
    }
  }
  return lines;
}

// Reads rows that must succeed.
std::vector<Row> readValid(ports::ByteSource& i_source,
                           const FilteredBlock& i_block,
                           const std::vector<uint64_t>& i_lines) {
  const auto rows = BlockProcessor::readRows(i_source, i_block, i_lines);
  REQUIRE(rows.has_value());
  return rows.value_or(std::vector<Row>{});
}

TEST_CASE("BlockProcessor shows lines that do not parse, and numbers them") {
  const std::string text = "--------- beginning of main\n" + logLine(1U) +
                           "damaged\n\n" + logLine(2U);

  const FilteredBlock block = filterText(BlockPosition{}, text);

  CHECK(block.byteCount == text.size());
  CHECK(block.lines->lineCount() == 5U);
  // Every line passes when there are no filters, logcat or not.
  CHECK(LineBits::count(*block.visible) == 5U);
}

TEST_CASE("BlockProcessor marks only the lines the filters show") {
  const std::string text =
      logLine(1U) + "damaged\n" + logLine(2U) + logLine(3U) + logLine(12U);
  const std::vector<Filter> hidden{
      filterOf(1U, FILTER_KIND_NEGATIVE, messageIs("message (2|3)$"))};

  const FilteredBlock block = filteredBlockOf(BlockPosition{}, text, hidden);

  // Hidden lines are still counted. The damaged line is not logcat, and its
  // message, which is its whole text, is not one the filter hides.
  CHECK(block.lines->lineCount() == 5U);
  CHECK(LineBits::count(*block.visible) == 3U);
  CHECK(LineBits::test(*block.visible, 0U));
  CHECK(LineBits::test(*block.visible, 1U));
  CHECK(LineBits::test(*block.visible, 4U));
}

TEST_CASE("BlockProcessor shows a last line without a newline") {
  std::string text = logLine(1U);
  text.pop_back();

  const FilteredBlock block = filterText(BlockPosition{}, text);

  CHECK(LineBits::count(*block.visible) == 1U);
}

TEST_CASE("BlockProcessor reads rows from anywhere in a block") {
  // The block starts after some other bytes of the file.
  const std::string before = "earlier block\n";
  std::string text;
  for (uint32_t number = 0U; number < 200U; ++number) {
    text += logLine(number);
  }
  MemoryByteSource source(before + text);
  source.limitReads(11U);
  const FilteredBlock block =
      filterText(BlockPosition{3U, before.size(), 1000U}, text);

  const std::vector<Row> rows =
      readValid(source, block, {0U, 1U, 63U, 64U, 199U, 5U});

  REQUIRE(rows.size() == 6U);
  const std::vector<uint32_t> expected{0U, 1U, 63U, 64U, 199U, 5U};
  for (size_t index = 0U; index < rows.size(); ++index) {
    CHECK(rows[index].id.segment == 3U);
    CHECK(rows[index].id.line == 1000U + expected[index]);
    CHECK(RowText::of(rows[index], rows[index].pid) ==
          std::to_string(expected[index]));
    CHECK(RowText::of(rows[index], rows[index].message) ==
          std::format("message {}", expected[index]));
  }
  CHECK(RowText::time(rows[0]) == "11-29 09:21:04.103");
  CHECK(RowText::of(rows[0], rows[0].tid) == "1356");
  CHECK(rows[0].level == LOG_LEVEL_INFO);
  CHECK(RowText::of(rows[0], rows[0].tag) == "Tag");
}

TEST_CASE(
    "BlockProcessor gives the line as written, and where its fields are") {
  // A padded tag and a Windows ending, an empty tag, and an empty message.
  const std::string padded =
      "11-29 09:21:04.103     7  1356 W Net     :   indented text";
  const std::string noTag = "11-29 09:21:04.103     7  1356 D         : text";
  const std::string noMessage = "2026-11-29 09:21:04.103 12345 7 E Net:";
  const std::string text = padded + "\r\n" + noTag + "\n" + noMessage;
  MemoryByteSource source(text);
  const FilteredBlock block = filterText(BlockPosition{}, text);

  // Positions, unlike views, stay right in a copy that outlives the original.
  std::vector<Row> rows;
  {
    const std::vector<Row> read = readValid(source, block, {0U, 1U, 2U});
    rows = read;
  }

  REQUIRE(rows.size() == 3U);
  const auto fields = [](const Row& i_row) {
    std::string all;
    for (const TextRange range :
         {RowText::timeRange(i_row), i_row.pid, i_row.tid, i_row.levelText,
          i_row.tag, i_row.message}) {
      all += std::format("[{}]", RowText::of(i_row, range));
    }
    return all;
  };
  CHECK(rows[0].line == padded);
  CHECK(fields(rows[0]) ==
        "[11-29 09:21:04.103][7][1356][W][Net][  indented text]");
  CHECK(rows[1].line == noTag);
  CHECK(fields(rows[1]) == "[11-29 09:21:04.103][7][1356][D][][text]");
  CHECK(rows[2].line == noMessage);
  CHECK(fields(rows[2]) == "[2026-11-29 09:21:04.103][12345][7][E][Net][]");
  // Also where an empty field is, it is inside the line.
  CHECK(rows[2].message.offset == noMessage.size());
}

// Lines ending in "\r\n", one that is not logcat, and one that is hidden.
constexpr std::string_view SEARCHED_TEXT =
    "11-29 09:21:04.103  7  8 W Net: lost\r\n"
    "not a log line: lost\r\n"
    "11-29 09:21:04.103  7  8 D Hidden: lost\r\n"
    "11-29 09:21:04.103  7  8 E Net: lost again\r\n"
    "11-29 09:21:04.103  7  8 E Audio: lost";

TEST_CASE("BlockProcessor searches the lines shown, each as written") {
  Predicate hidden;
  hidden.tag = TextMatch{"Hidden", false};
  const auto found = [&hidden](const std::string& i_pattern) {
    LayerSet layers;
    layers.filters[LAYER_FILTERS] = {
        filterOf(1U, FILTER_KIND_NEGATIVE, hidden)};
    layers.filters[LAYER_SEARCH] = {
        filterOf(0U, FILTER_KIND_POSITIVE, lineIs(i_pattern))};
    const LayeredBlock block =
        layeredBlockOf(BlockPosition{}, SEARCHED_TEXT, layers);
    return linesOf(block, LAYER_SEARCH);
  };

  // "$" is the end of the text, before the line ending.
  // The line that is not logcat is searched as written too.
  CHECK(found("lost$") == std::vector<uint64_t>{0U, 1U, 4U});
  // Across fields, joined by one space with ':' after the tag, from the start
  // of the search line.
  CHECK(found("^11-29 .* E Net: lost") == std::vector<uint64_t>{3U});
  CHECK(found("E Net lost").empty());
  CHECK(found("W Net|Audio") == std::vector<uint64_t>{0U, 4U});
  CHECK(found("absent").empty());
}

TEST_CASE("BlockProcessor lets a layer pass only what the layers below pass") {
  LayerSet layers;
  layers.filters[LAYER_FILTERS] = {
      filterOf(1U, FILTER_KIND_NEGATIVE, messageIs("again"))};
  layers.filters[LAYER_QUICK] = {
      filterOf(0U, FILTER_KIND_POSITIVE, messageIs("lost"))};
  layers.filters[LAYER_SEARCH] = {
      filterOf(0U, FILTER_KIND_POSITIVE, lineIs("E "))};

  const LayeredBlock block =
      layeredBlockOf(BlockPosition{}, SEARCHED_TEXT, layers);

  // Line 1 is not logcat: its message, its whole text, holds "lost".
  CHECK(linesOf(block, LAYER_FILTERS) == std::vector<uint64_t>{0U, 1U, 2U, 4U});
  CHECK(linesOf(block, LAYER_QUICK) == std::vector<uint64_t>{0U, 1U, 2U, 4U});
  CHECK(linesOf(block, LAYER_SEARCH) == std::vector<uint64_t>{4U});
  CHECK(block.counts[LAYER_FILTERS] == 4U);
  CHECK(block.counts[LAYER_SEARCH] == 1U);
}

TEST_CASE("BlockProcessor makes an empty layer share the bits below it") {
  LayerSet layers;
  layers.filters[LAYER_FILTERS] = {
      filterOf(1U, FILTER_KIND_NEGATIVE, messageIs("again"))};

  const LayeredBlock block =
      layeredBlockOf(BlockPosition{}, SEARCHED_TEXT, layers);

  CHECK(block.passed[LAYER_QUICK] == block.passed[LAYER_FILTERS]);
  CHECK(block.passed[LAYER_SEARCH] == block.passed[LAYER_FILTERS]);
  CHECK(block.counts[LAYER_SEARCH] == block.counts[LAYER_FILTERS]);
  // With no filters at all, every line passes, logcat or not.
  const LayeredBlock plain =
      layeredBlockOf(BlockPosition{}, SEARCHED_TEXT, LayerSet{});
  CHECK(plain.passed[LAYER_SEARCH] == plain.passed[LAYER_FILTERS]);
  CHECK(plain.counts[LAYER_FILTERS] == 5U);
}

TEST_CASE("BlockProcessor evaluates only the layers asked for") {
  LayerSet layers;
  layers.filters[LAYER_FILTERS] = {
      filterOf(1U, FILTER_KIND_NEGATIVE, messageIs("again"))};
  layers.filters[LAYER_QUICK] = {
      filterOf(0U, FILTER_KIND_POSITIVE, messageIs("lost"))};
  const LayeredBlock before =
      layeredBlockOf(BlockPosition{}, SEARCHED_TEXT, layers);

  // Another search, which leaves the bits of the layers below as they are.
  LayerSet next = layers;
  next.filters[LAYER_SEARCH] = {
      filterOf(0U, FILTER_KIND_POSITIVE, lineIs("Audio"))};
  ++next.versions[LAYER_SEARCH];
  ReadBuffer buffer;
  LayerRules rules = BlockProcessor::rulesOf(next, 0U, nullptr);
  REQUIRE(
      BlockProcessor::compile(next, LAYER_SEARCH, buffer, rules).has_value());
  const auto bytes = std::as_bytes(std::span(SEARCHED_TEXT));
  REQUIRE(BlockProcessor::needsBytes(before, LAYER_SEARCH, rules));
  const LayeredBlock after = BlockProcessor::evaluate(
      before, bytes, LAYER_SEARCH, rules, next.versions);

  CHECK(after.passed[LAYER_FILTERS] == before.passed[LAYER_FILTERS]);
  CHECK(after.passed[LAYER_QUICK] == before.passed[LAYER_QUICK]);
  CHECK(linesOf(after, LAYER_SEARCH) == std::vector<uint64_t>{4U});
  CHECK(after.versions[LAYER_SEARCH] == 1U);
  CHECK(after.versions[LAYER_FILTERS] == 0U);
}

TEST_CASE("BlockProcessor needs no bytes when nothing is left to evaluate") {
  LayerSet layers;
  layers.filters[LAYER_FILTERS] = {
      filterOf(1U, FILTER_KIND_NEGATIVE, messageIs("lost"))};
  const LayeredBlock hidden =
      layeredBlockOf(BlockPosition{}, SEARCHED_TEXT, layers);
  REQUIRE(hidden.counts[LAYER_FILTERS] == 0U);

  // No line passes layer 1, so a layer above it is known without a read.
  LayerSet next = layers;
  next.filters[LAYER_QUICK] = {
      filterOf(0U, FILTER_KIND_POSITIVE, messageIs("lost"))};
  ++next.versions[LAYER_QUICK];
  const LayerRules rules = BlockProcessor::rulesOf(next, 0U, nullptr);
  CHECK_FALSE(BlockProcessor::needsBytes(hidden, LAYER_QUICK, rules));
  const LayeredBlock after = BlockProcessor::evaluate(
      hidden, std::span<const std::byte>{}, LAYER_QUICK, rules, next.versions);
  CHECK(after.counts[LAYER_QUICK] == 0U);
  CHECK(after.counts[LAYER_SEARCH] == 0U);
  CHECK(after.versions[LAYER_QUICK] == 1U);

  // An empty layer, or one that does not cover the block, needs none either.
  const LayeredBlock shown =
      layeredBlockOf(BlockPosition{}, SEARCHED_TEXT, LayerSet{});
  CHECK_FALSE(BlockProcessor::needsBytes(
      shown, LAYER_QUICK, BlockProcessor::rulesOf(LayerSet{}, 0U, nullptr)));
  LayerSet limited;
  limited.filters[LAYER_SEARCH] = {
      filterOf(0U, FILTER_KIND_POSITIVE, lineIs("lost"))};
  limited.limits[LAYER_SEARCH] = 2U;
  CHECK(BlockProcessor::needsBytes(
      shown, LAYER_SEARCH, BlockProcessor::rulesOf(limited, 1U, nullptr)));
  CHECK_FALSE(BlockProcessor::needsBytes(
      shown, LAYER_SEARCH, BlockProcessor::rulesOf(limited, 2U, nullptr)));
}

TEST_CASE("BlockProcessor: a layer covers no block its summary rules out") {
  Predicate errors;
  errors.levels = static_cast<LevelMask>(1U << LOG_LEVEL_ERROR);
  LayerSet layers;
  layers.filters[LAYER_QUICK] = {filterOf(0U, FILTER_KIND_POSITIVE, errors)};
  const BlockSummary debugOnly{static_cast<LevelMask>(1U << LOG_LEVEL_DEBUG)};

  // Without a summary only the limit says.
  CHECK(BlockProcessor::rulesOf(layers, 0U, nullptr)[LAYER_QUICK].covers);
  const LayerRules rules = BlockProcessor::rulesOf(layers, 0U, &debugOnly);
  CHECK_FALSE(rules[LAYER_QUICK].covers);
  CHECK(rules[LAYER_FILTERS].covers);

  // A summary does not widen a limit.
  const BlockSummary withErrors{errors.levels};
  CHECK(BlockProcessor::rulesOf(layers, 1U, &withErrors)[LAYER_QUICK].covers);
  layers.limits[LAYER_QUICK] = 1U;
  CHECK_FALSE(
      BlockProcessor::rulesOf(layers, 1U, &withErrors)[LAYER_QUICK].covers);
}

TEST_CASE("BlockProcessor evaluates no line of a block after a layer's limit") {
  LayerSet layers;
  layers.filters[LAYER_SEARCH] = {
      filterOf(0U, FILTER_KIND_POSITIVE, lineIs("lost"))};
  layers.limits[LAYER_SEARCH] = 1U;

  const LayeredBlock inside =
      layeredBlockOf(BlockPosition{}, SEARCHED_TEXT, layers, 0U);
  const LayeredBlock outside =
      layeredBlockOf(BlockPosition{}, SEARCHED_TEXT, layers, 1U);

  // Every line holds "lost", also the one that is not logcat.
  CHECK(inside.counts[LAYER_SEARCH] == 5U);
  CHECK(outside.counts[LAYER_SEARCH] == 0U);
  // The layers below are not limited.
  CHECK(outside.counts[LAYER_QUICK] == 5U);
}

TEST_CASE("BlockProcessor leaves out lines that are not there") {
  const std::string text = "damaged\n" + logLine(1U);
  MemoryByteSource source(text);
  const FilteredBlock block = filterText(BlockPosition{}, text);

  // Line 2 is past the block's end. Line 0 is not logcat, and still a row.
  const std::vector<Row> rows = readValid(source, block, {0U, 1U, 2U});

  REQUIRE(rows.size() == 2U);
  CHECK(rows[0].id.line == 0U);
  CHECK(rows[0].line == "damaged");
  CHECK(rows[0].level == LOG_LEVEL_UNKNOWN);
  CHECK(RowText::of(rows[0], rows[0].message) == "damaged");
  CHECK(RowText::time(rows[0]).empty());
  CHECK(RowText::of(rows[0], rows[0].tag).empty());
  CHECK(rows[1].id.line == 1U);
}

TEST_CASE("BlockProcessor reports a file that cannot be read any more") {
  const std::string text = logLine(1U) + logLine(2U);
  MemoryByteSource source(text);
  const FilteredBlock block = filterText(BlockPosition{}, text);
  const std::vector<uint64_t> lines{0U};

  SECTION("shorter than before") { source.truncate(10U); }
  SECTION("failing") { source.failFrom(0U); }

  const auto rows = BlockProcessor::readRows(source, block, lines);

  REQUIRE_FALSE(rows.has_value());
  CHECK(rows.error().code == base::ERROR_CODE_IO);
}

}  // namespace
}  // namespace iv::logcat
