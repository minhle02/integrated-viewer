#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "MemoryByteSource.h"
#include "NoFilters.h"
#include "iv/logcat/core/LineBits.h"
#include "iv/logcat/engine/BlockProcessor.h"
#include "iv/logcat/engine/RowText.h"

namespace iv::logcat {
namespace {

std::string logLine(const uint32_t i_number) {
  return std::format("11-29 09:21:04.103  {:4}  1356 I Tag     : message {}\n",
                     i_number, i_number);
}

FilteredBlock filterText(const BlockPosition& i_position,
                         const std::string_view i_text) {
  FilterEvaluator filters = noFilters();
  return BlockProcessor::filterBlock(i_position,
                                     std::as_bytes(std::span(i_text)), filters);
}

// Reads rows that must succeed.
std::vector<Row> readValid(ports::ByteSource& i_source,
                           const FilteredBlock& i_block,
                           const std::vector<uint64_t>& i_lines) {
  FilterEvaluator filters = noFilters();
  const auto rows =
      BlockProcessor::readRows(i_source, i_block, i_lines, filters);
  REQUIRE(rows.has_value());
  return rows.value_or(std::vector<Row>{});
}

TEST_CASE("BlockProcessor hides lines that do not parse but numbers them") {
  const std::string text = "--------- beginning of main\n" + logLine(1U) +
                           "damaged\n\n" + logLine(2U);

  const FilteredBlock block = filterText(BlockPosition{}, text);

  CHECK(block.byteCount == text.size());
  CHECK(block.lines->lineCount() == 5U);
  CHECK(LineBits::count(block.visibleBits) == 2U);
  CHECK(LineBits::test(block.visibleBits, 1U));
  CHECK(LineBits::test(block.visibleBits, 4U));
}

TEST_CASE("BlockProcessor marks only the lines the filters show") {
  const std::string text =
      logLine(1U) + "damaged\n" + logLine(2U) + logLine(3U) + logLine(12U);
  FilterSet set;
  Predicate hidden;
  hidden.message = TextMatch{"message (2|3)$", false};
  set.filters.push_back(Filter{1U, FILTER_KIND_NEGATIVE, true, hidden});
  auto filters = FilterEvaluator::create(set);
  REQUIRE(filters.has_value());

  const FilteredBlock block = BlockProcessor::filterBlock(
      BlockPosition{}, std::as_bytes(std::span(text)), *filters);

  // Hidden lines are still counted.
  CHECK(block.lines->lineCount() == 5U);
  CHECK(LineBits::count(block.visibleBits) == 2U);
  CHECK(LineBits::test(block.visibleBits, 0U));
  CHECK(LineBits::test(block.visibleBits, 4U));
}

TEST_CASE("BlockProcessor shows a last line without a newline") {
  std::string text = logLine(1U);
  text.pop_back();

  const FilteredBlock block = filterText(BlockPosition{}, text);

  CHECK(LineBits::count(block.visibleBits) == 1U);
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
  CHECK(RowText::of(rows[0], rows[0].time) == "11-29 09:21:04.103");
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
    for (const TextRange range : {i_row.time, i_row.pid, i_row.tid,
                                  i_row.levelText, i_row.tag, i_row.message}) {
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

TEST_CASE("BlockProcessor says which filters match each row") {
  const std::string text = logLine(1U) + logLine(2U);
  MemoryByteSource source(text);
  const FilteredBlock block = filterText(BlockPosition{}, text);
  Predicate two;
  two.message = TextMatch{"message 2", false};
  auto filters = FilterEvaluator::create(
      FilterSet{{Filter{4U, FILTER_KIND_COLOR, true, two}}, {}});
  REQUIRE(filters.has_value());

  const auto rows = BlockProcessor::readRows(
      source, block, std::vector<uint64_t>{0U, 1U}, *filters);

  REQUIRE(rows.has_value());
  REQUIRE(rows->size() == 2U);
  CHECK(rows->at(0U).matchingFilters.empty());
  CHECK(rows->at(1U).matchingFilters == std::vector<FilterId>{4U});
}

TEST_CASE("BlockProcessor searches the lines shown, each as written") {
  // Lines ending in "\r\n", one that does not parse, and one that is hidden.
  const std::string text =
      "11-29 09:21:04.103  7  8 W Net: lost\r\n"
      "not a log line: lost\r\n"
      "11-29 09:21:04.103  7  8 D Hidden: lost\r\n"
      "11-29 09:21:04.103  7  8 E Net: lost again\r\n"
      "11-29 09:21:04.103  7  8 E Audio: lost";
  FilterSet set;
  Predicate hidden;
  hidden.tag = TextMatch{"Hidden", false};
  set.filters.push_back(Filter{1U, FILTER_KIND_NEGATIVE, true, hidden});
  auto filters = FilterEvaluator::create(set);
  REQUIRE(filters.has_value());
  const auto bytes = std::as_bytes(std::span(text));
  const FilteredBlock block =
      BlockProcessor::filterBlock(BlockPosition{}, bytes, *filters);

  const auto found = [&block, bytes](const std::string& i_pattern) {
    auto matcher = TextMatcher::create(
        std::vector<TextMatch>{TextMatch{i_pattern, false}});
    REQUIRE(matcher.has_value());
    const FilteredBlock result =
        BlockProcessor::searchBlock(block, bytes, *matcher);
    CHECK(result.lines == block.lines);  // shared, not copied
    std::vector<uint64_t> lines;
    for (uint64_t line = 0U; line < result.lines->lineCount(); ++line) {
      if (LineBits::test(result.visibleBits, line)) {
        lines.push_back(line);
      }
    }
    return lines;
  };

  // "$" is the end of the text, before the line ending.
  CHECK(found("lost$") == std::vector<uint64_t>{0U, 4U});
  // Across fields, from the start of the line.
  CHECK(found("^11-29 .* E Net: lost") == std::vector<uint64_t>{3U});
  CHECK(found("W Net|Audio") == std::vector<uint64_t>{0U, 4U});
  CHECK(found("absent").empty());
}

TEST_CASE("BlockProcessor leaves out lines it cannot give") {
  const std::string text = "damaged\n" + logLine(1U);
  MemoryByteSource source(text);
  const FilteredBlock block = filterText(BlockPosition{}, text);

  const std::vector<Row> rows = readValid(source, block, {0U, 1U, 2U});

  REQUIRE(rows.size() == 1U);
  CHECK(rows[0].id.line == 1U);
}

TEST_CASE("BlockProcessor reports a file that cannot be read any more") {
  const std::string text = logLine(1U) + logLine(2U);
  MemoryByteSource source(text);
  const FilteredBlock block = filterText(BlockPosition{}, text);
  const std::vector<uint64_t> lines{0U};

  SECTION("shorter than before") { source.truncate(10U); }
  SECTION("failing") { source.failFrom(0U); }

  FilterEvaluator filters = noFilters();
  const auto rows = BlockProcessor::readRows(source, block, lines, filters);

  REQUIRE_FALSE(rows.has_value());
  CHECK(rows.error().code == base::ERROR_CODE_IO);
}

}  // namespace
}  // namespace iv::logcat
