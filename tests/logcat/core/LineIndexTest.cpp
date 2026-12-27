#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "iv/logcat/core/LineIndex.h"
#include "support/Required.h"

namespace iv::logcat {
namespace {

// Feeds i_text in pieces of i_chunkSize bytes.
LineIndex indexOf(const std::string_view i_text, const size_t i_chunkSize) {
  LineIndex index;
  const auto bytes = std::as_bytes(std::span(i_text));
  for (size_t start = 0U; start < bytes.size(); start += i_chunkSize) {
    index.feed(
        bytes.subspan(start, std::min(i_chunkSize, bytes.size() - start)));
  }
  return index;
}

// The location of a line that must exist.
LineLocation locateValid(const LineIndex& i_index, const uint64_t i_line) {
  const auto location = i_index.locate(i_line);
  REQUIRE(location.has_value());
  return location.value_or(LineLocation{});
}

// Reads a line the way the engine does: take the group, then skip lines.
std::string_view readLine(const std::string_view i_text,
                          const LineLocation& i_location) {
  std::string_view group = i_text.substr(
      static_cast<size_t>(i_location.offset),
      static_cast<size_t>(i_location.endOffset - i_location.offset));
  for (uint32_t skipped = 0U; skipped < i_location.skipCount; ++skipped) {
    group.remove_prefix(group.find('\n') + 1U);
  }
  return group.substr(0, group.find('\n'));
}

// i_count lines of 10 bytes each, newline included.
std::string tenByteLines(const size_t i_count) {
  std::string text;
  for (size_t line = 0U; line < i_count; ++line) {
    text += "123456789\n";
  }
  return text;
}

struct CountCase {
  std::string_view text;
  uint64_t lineCount;
};

TEST_CASE("LineIndex made from lengths locates lines as one fed the text") {
  std::vector<uint32_t> lengths;
  std::string text;
  for (uint32_t line = 0U; line < 200U; ++line) {
    const std::string one = std::string(line % 7U, 'x') + "\n";
    lengths.push_back(static_cast<uint32_t>(one.size()));
    text += one;
  }
  LineIndex fed;
  fed.feed(std::as_bytes(std::span(text)));

  const LineIndex made = LineIndex::fromLengths(lengths);

  REQUIRE(made.lineCount() == fed.lineCount());
  for (uint64_t line = 0U; line <= 200U; ++line) {
    CAPTURE(line);
    const auto left = made.locate(line);
    const auto right = fed.locate(line);
    REQUIRE(left.has_value() == right.has_value());
    if (left) {
      CHECK(left->offset == testsupport::Required::of(right).offset);
      CHECK(left->endOffset == testsupport::Required::of(right).endOffset);
      CHECK(left->skipCount == testsupport::Required::of(right).skipCount);
    }
  }
}

TEST_CASE("LineIndex counts lines") {
  const CountCase testCase = GENERATE(values<CountCase>({
      {"", 0U},
      {"a", 1U},
      {"a\n", 1U},
      {"\n\n", 2U},
      {"a\nb", 2U},
  }));
  CAPTURE(testCase.text);

  const LineIndex index = indexOf(testCase.text, 1U);

  CHECK(index.lineCount() == testCase.lineCount);
  CHECK_FALSE(index.locate(testCase.lineCount).has_value());
}

TEST_CASE("LineIndex locates lines around a checkpoint") {
  const std::string text = tenByteLines(150U);
  const LineIndex index = indexOf(text, text.size());

  const LineLocation first = locateValid(index, 0U);
  CHECK(first.offset == 0U);
  CHECK(first.endOffset == 640U);
  CHECK(first.skipCount == 0U);

  const LineLocation lastOfGroup = locateValid(index, 63U);
  CHECK(lastOfGroup.offset == 0U);
  CHECK(lastOfGroup.skipCount == 63U);

  const LineLocation secondGroup = locateValid(index, 64U);
  CHECK(secondGroup.offset == 640U);
  CHECK(secondGroup.endOffset == 1280U);
  CHECK(secondGroup.skipCount == 0U);

  const LineLocation lastGroup = locateValid(index, 128U);
  CHECK(lastGroup.offset == 1280U);
  CHECK(lastGroup.endOffset == 1500U);
  CHECK(lastGroup.skipCount == 0U);
}

TEST_CASE("LineIndex has no line after a final checkpoint") {
  const std::string text = tenByteLines(64U);
  const LineIndex index = indexOf(text, text.size());

  CHECK(index.lineCount() == 64U);
  CHECK(locateValid(index, 63U).endOffset == 640U);
  CHECK_FALSE(index.locate(64U).has_value());
}

TEST_CASE("LineIndex finds every line, however the text is split") {
  const size_t chunkSize = GENERATE(size_t{1}, size_t{7}, size_t{1000});
  CAPTURE(chunkSize);

  // Lines of 0 to 96 characters, the last one without a newline.
  std::string text;
  std::vector<std::string> lines;
  for (size_t number = 0U; number < 300U; ++number) {
    lines.push_back(
        std::string(number * 37U % 97U, static_cast<char>('a' + number % 26U)));
    text += lines.back();
    if (number + 1U < 300U) {
      text += '\n';
    }
  }

  const LineIndex index = indexOf(text, chunkSize);

  REQUIRE(index.lineCount() == lines.size());
  for (size_t number = 0U; number < lines.size(); ++number) {
    CAPTURE(number);
    CHECK(readLine(text, locateValid(index, number)) == lines[number]);
  }
}

}  // namespace
}  // namespace iv::logcat
