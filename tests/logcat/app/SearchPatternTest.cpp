#include <catch2/catch_test_macros.hpp>
#include <array>
#include <string>
#include <string_view>

#include "iv/logcat/app/search/SearchPattern.h"
#include "iv/logcat/core/TextMatcher.h"

namespace iv::logcat {
namespace {

// Whether the text, searched as it is, is found in i_line.
bool finds(const std::string_view i_text, const std::string_view i_line) {
  const std::array<TextMatch, 1> matches = {
      TextMatch{SearchPattern::literal(i_text), false}};
  const auto matcher = TextMatcher::create(matches);
  REQUIRE(matcher.has_value());
  return matcher->matchesAny(i_line);
}

}  // namespace

TEST_CASE("Text without punctuation is left as it is") {
  CHECK(SearchPattern::literal("line 4 of_the log") == "line 4 of_the log");
  CHECK(SearchPattern::literal("") == "");
  CHECK(SearchPattern::literal("로그 오류") == "로그 오류");
}

TEST_CASE("Every punctuation mark of a regex is escaped") {
  CHECK(SearchPattern::literal("a.b") == "a\\.b");
  CHECK(SearchPattern::literal("(x)|[y]{2}") == "\\(x\\)\\|\\[y\\]\\{2\\}");
  CHECK(SearchPattern::literal("^$*+?") == "\\^\\$\\*\\+\\?");
  CHECK(SearchPattern::literal("C:\\dir") == "C\\:\\\\dir");
}

TEST_CASE("The pattern finds exactly the text, and nothing a regex would") {
  CHECK(finds("a.b", "xx a.b yy"));
  CHECK_FALSE(finds("a.b", "xx axb yy"));
  CHECK(finds("(timeout", "E net: (timeout after 3s"));
  CHECK(finds("[a-z]+", "see [a-z]+ here"));
  CHECK_FALSE(finds("[a-z]+", "see abc here"));
  CHECK(finds("a|b", "a|b"));
  CHECK_FALSE(finds("a|b", "a"));
  CHECK(finds("$5.00 (+tax)?", "total $5.00 (+tax)?"));
  CHECK(finds("^start", "a ^start"));
  CHECK_FALSE(finds("^start", "start of line"));
  CHECK(finds("end$", "the end$ of it"));
  CHECK(finds("C:\\path\\file", "open C:\\path\\file now"));
  CHECK(finds("x{2}", "x{2}"));
  CHECK_FALSE(finds("x{2}", "xx"));
  CHECK(finds("\\d", "a \\d b"));
  CHECK_FALSE(finds("\\d", "a 5 b"));
  CHECK(finds("한글.*", "로그 한글.* 끝"));
  CHECK_FALSE(finds("한글.*", "로그 한글 끝"));
  CHECK(finds("a\tb", "a\tb"));
}

}  // namespace iv::logcat
