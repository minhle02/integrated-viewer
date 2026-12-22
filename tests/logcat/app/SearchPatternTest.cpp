#include <array>
#include <catch2/catch_test_macros.hpp>
#include <initializer_list>
#include <string>
#include <string_view>

#include "iv/logcat/app/search/SearchPattern.h"
#include "iv/logcat/core/TextMatcher.h"

namespace iv::logcat {
namespace {

// Whether the pattern is found in i_line, as the engine reads it.
bool matches(const std::string& i_pattern, const std::string_view i_line) {
  const std::array<TextMatch, 1> patterns = {TextMatch{i_pattern, false}};
  const auto matcher = TextMatcher::create(patterns);
  REQUIRE(matcher.has_value());
  return matcher->matchesAny(i_line);
}

// Whether the text, searched as it is, is found in i_line.
bool finds(const std::string_view i_text, const std::string_view i_line) {
  return matches(SearchPattern::literal(i_text), i_line);
}

// Whether the text, searched as words, is found in i_line.
bool findsWords(const std::string_view i_text, const std::string_view i_line) {
  return matches(SearchPattern::words(i_text), i_line);
}

// A search line, as the engine builds it, and that line as logcat writes it.
constexpr std::string_view LINE =
    "11-29 00:00:00.001 16320 16329 I WindowManager: Start activity";
constexpr std::string_view SHORT_LINE =
    "11-24 18:12:31.877 378 378 W Zygote: Class not found for preloading: "
    "android.app.ActivityManager$RecentTaskInfo-IA";
constexpr std::string_view SHORT_LINE_AS_WRITTEN =
    "11-24 18:12:31.877   378   378 W Zygote  : Class not found for "
    "preloading: android.app.ActivityManager$RecentTaskInfo-IA";

// The pattern of words with what is between them.
std::string joined(std::initializer_list<std::string_view> i_words) {
  std::string pattern;
  for (const std::string_view word : i_words) {
    if (!pattern.empty()) {
      pattern += R"([\s`~!@#$%^&*()\-=+\[{\]}\\|;:'",.<>/?]+)";
    }
    pattern += word;
  }
  return pattern;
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

TEST_CASE("The separators are the default word separators of VSCode") {
  constexpr std::string_view VSCODE = "`~!@#$%^&*()-=+[{]}\\|;:'\",.<>/?";
  for (int code = 0; code < 256; ++code) {
    const auto one = static_cast<char>(code);
    CAPTURE(code);
    CHECK(SearchPattern::isSeparator(one) == VSCODE.contains(one));
  }
}

TEST_CASE("Words: the text becomes its words, with separators between them") {
  CHECK(SearchPattern::words("timeout") == "timeout");
  CHECK(SearchPattern::words("WindowManager: Start") ==
        joined({"WindowManager", "Start"}));
  CHECK(SearchPattern::words("  com.android.systemui  ") ==
        joined({"com", "android", "systemui"}));
  // Separators at the ends are dropped, and '_' is part of a word.
  CHECK(SearchPattern::words(": my_tag ;") == "my_tag");
  CHECK(SearchPattern::words("#a1f") == "a1f");
  CHECK(SearchPattern::words("로그 오류") == joined({"로그", "오류"}));
  // No words: the text as it is.
  CHECK(SearchPattern::words("->") == "\\-\\>");
  CHECK(SearchPattern::words(" ") == " ");
  CHECK(SearchPattern::words("") == "");
}

TEST_CASE("Words: found in order, next to each other, across separators") {
  CHECK(findsWords("WindowManager Start", LINE));
  CHECK(findsWords("WindowManager: Start", LINE));
  CHECK(findsWords("WindowManager:::  Start", LINE));
  CHECK(findsWords(LINE, LINE));
  // A line copied from logcat, with its padding, finds its search line.
  CHECK(findsWords(SHORT_LINE_AS_WRITTEN, SHORT_LINE));
  CHECK(findsWords("ActivityManager RecentTaskInfo IA", SHORT_LINE));
  CHECK_FALSE(findsWords("Start WindowManager", LINE));
  CHECK_FALSE(findsWords("WindowManager activity", LINE));
  CHECK_FALSE(findsWords("WindowManagerStart", LINE));
}

TEST_CASE("Words: the first and the last may be parts of words, not others") {
  // The end of a word, then the start of one.
  CHECK(findsWords("Manager: Sta", LINE));
  CHECK(findsWords("Manager", LINE));
  CHECK(findsWords("indowMan", LINE));
  // The first word must end where the line's word ends.
  CHECK_FALSE(findsWords("Window Start", LINE));
  // The last word must start where the line's word starts.
  CHECK_FALSE(findsWords("WindowManager tart", LINE));
  // A word in the middle must be a full word.
  CHECK_FALSE(findsWords("I Manager Start", LINE));
  CHECK_FALSE(findsWords("I WindowManage Start", LINE));
  CHECK(findsWords("I WindowManager Start", LINE));
  // '_' joins a word, so it is not a separator in the line either.
  CHECK_FALSE(findsWords("my tag", "11-29 I my_tag: x"));
  CHECK(findsWords("my_tag x", "11-29 I my_tag: x"));
}

TEST_CASE("Words: a text with no words is found as it is") {
  CHECK(findsWords("->", "a -> b"));
  CHECK_FALSE(findsWords("->", "a - > b"));
}

TEST_CASE("A regular expression is exact on the search line") {
  // With Re on, the text goes as it is: no words, and '@' or ':' match only
  // themselves.
  CHECK(matches("WindowManager: S.art", LINE));
  CHECK_FALSE(matches("WindowManager S.art", LINE));
  CHECK(matches("Zygote@Class", "x Zygote@Class y"));
  CHECK_FALSE(matches("Zygote@Class", "Zygote: Class"));
}

}  // namespace iv::logcat
