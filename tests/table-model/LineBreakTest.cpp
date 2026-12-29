#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "iv/ui/LineBreak.h"

namespace iv::ui {
namespace {

// A text in lines of i_width bytes, as a font of one width would give.
std::vector<std::string> linesOf(const std::string_view i_text,
                                 const size_t i_width) {
  std::vector<std::string> lines;
  size_t from = 0U;
  while (i_text.size() - from > i_width) {
    const size_t end = LineBreak::end(i_text, from, from + i_width);
    lines.emplace_back(i_text.substr(from, end - from));
    from = end;
  }
  lines.emplace_back(i_text.substr(from));
  return lines;
}

using Lines = std::vector<std::string>;

}  // namespace

TEST_CASE("A line ends after the last space that fits") {
  CHECK(linesOf("one two three", 9U) == Lines{"one two ", "three"});
  // Not after the comma, although more would fit.
  CHECK(linesOf("abcde fg,hijk", 10U) == Lines{"abcde ", "fg,hijk"});
}

TEST_CASE("Spaces at the edge stay with the line they end") {
  CHECK(linesOf("one two", 3U) == Lines{"one ", "two"});
  CHECK(linesOf("one   two", 3U) == Lines{"one   ", "two"});
  CHECK(linesOf("one   ", 3U) == Lines{"one   ", ""});
}

TEST_CASE("Without a space, a line ends after the last separator that fits") {
  CHECK(linesOf("com.example.car", 12U) == Lines{"com.example.", "car"});
  CHECK(linesOf(R"({"doors":{"left":1})", 12U) ==
        Lines{R"({"doors":)", R"({"left":1})"});
  CHECK(linesOf("key=value", 6U) == Lines{"key=", "value"});
}

TEST_CASE("A space or separator in the first half does not end a line") {
  CHECK(linesOf("id abcdefghijkl", 10U) == Lines{"id abcdefg", "hijkl"});
  CHECK(linesOf("a:bcdefghijkl", 10U) == Lines{"a:bcdefghi", "jkl"});
}

TEST_CASE("No line ends after a separator between digits or separators") {
  CHECK(linesOf("abcd21.567", 8U) == Lines{"abcd21.5", "67"});
  CHECK(linesOf("ab10:15:02", 7U) == Lines{"ab10:15", ":02"});
  CHECK(linesOf("http://host", 6U) == Lines{"http:/", "/host"});
  CHECK(linesOf("a=http://host", 9U) == Lines{"a=http://", "host"});
}

TEST_CASE("Lines hold every byte of a text, and none is empty") {
  // Letters, digits, spaces and separators in an order that repeats late.
  constexpr std::string_view FROM = "ab 1,:/ .9}c  =";
  uint32_t random = 7U;
  std::string text;
  for (uint32_t at = 0U; at < 2000U; ++at) {
    random = random * 1664525U + 1013904223U;
    text += FROM[(random >> 16U) % FROM.size()];
  }
  text += "end";
  for (size_t width = 1U; width < 40U; ++width) {
    std::string joined;
    for (const std::string& line : linesOf(text, width)) {
      REQUIRE_FALSE(line.empty());
      // Only the spaces at its end can go past the width.
      REQUIRE(line.find_last_not_of(' ') + 1U <= width);
      joined += line;
    }
    REQUIRE(joined == text);
  }
}

}  // namespace iv::ui
