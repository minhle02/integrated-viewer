#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "iv/logcat/core/TextMatcher.h"

namespace iv::logcat {
namespace {

TextMatcher matcherOf(const std::vector<TextMatch>& i_matches) {
  auto matcher = TextMatcher::create(i_matches);
  REQUIRE(matcher.has_value());
  return std::move(*matcher);
}

TextMatcher matcherOf(const std::string& i_pattern,
                      const bool i_ignoreCase = false) {
  return matcherOf(std::vector<TextMatch>{{i_pattern, i_ignoreCase}});
}

// The patterns found, as their indices.
std::vector<size_t> foundIn(const TextMatcher& i_matcher,
                            const std::string_view i_text) {
  std::vector<uint8_t> found;
  i_matcher.findAll(i_text, found);
  std::vector<size_t> indices;
  for (size_t index = 0U; index < found.size(); ++index) {
    if (found[index] != 0U) {
      indices.push_back(index);
    }
  }
  return indices;
}

struct Case {
  const char* pattern;
  const char* text;
  bool found;
};

TEST_CASE("TextMatcher finds a pattern anywhere in the text") {
  const Case testCase = GENERATE(values<Case>({
      {"time", "a timeout", true},
      {"timeout", "time out", false},
      {"^a", "a b", true},
      {"^b", "a b", false},
      {"b$", "a b", true},
      {"code=-?\\d+", "failed, code=-12 here", true},
      {"code=-?\\d+", "code=none", false},
      {"fail|error", "an error", true},
      {"a.c", "abc", true},
      {"a\\.c", "abc", false},
      {"", "anything", true},
      {"a", "", false},
      {"^$", "", true},
  }));
  CAPTURE(testCase.pattern, testCase.text);

  const TextMatcher matcher = matcherOf(testCase.pattern);

  CHECK(matcher.matchesAny(testCase.text) == testCase.found);
}

TEST_CASE("TextMatcher heeds case unless told to ignore it") {
  CHECK_FALSE(matcherOf("Error").matchesAny("an ERROR"));
  CHECK(matcherOf("Error", true).matchesAny("an ERROR"));
  // Also for letters beyond English: e-acute and E-acute in UTF-8.
  CHECK(matcherOf("\xc3\xa9", true).matchesAny("\xc3\x89"));
}

TEST_CASE("TextMatcher takes any bytes as text") {
  const std::string text =
      std::string("bad \xff\xfe\xc3 bytes ") + '\0' + " and a zero \x80";

  CHECK(matcherOf("zero").matchesAny(text));
  CHECK_FALSE(matcherOf("none").matchesAny(text));
}

TEST_CASE("TextMatcher searches for several patterns at once") {
  // Case is chosen for each pattern, also when they are joined.
  const TextMatcher matcher =
      matcherOf({{"alpha", false}, {"^beta|gamma$", true}, {"delta", false}});
  using Indices = std::vector<size_t>;

  CHECK(foundIn(matcher, "alpha") == Indices{0U});
  CHECK(foundIn(matcher, "BETA first") == Indices{1U});
  CHECK(foundIn(matcher, "ends in Gamma") == Indices{1U});
  CHECK(foundIn(matcher, "delta then alpha") == Indices{0U, 2U});
  CHECK(foundIn(matcher, "beta alpha delta") == Indices{0U, 1U, 2U});
  CHECK(foundIn(matcher, "ALPHA, DELTA, not beta").empty());
  CHECK_FALSE(matcher.matchesAny("ALPHA, DELTA, not beta"));
  CHECK(matcher.matchesAny("delta"));
}

TEST_CASE("TextMatcher without patterns matches nothing") {
  const TextMatcher matcher = matcherOf(std::vector<TextMatch>{});

  CHECK_FALSE(matcher.matchesAny("anything"));
  CHECK(foundIn(matcher, "").empty());
}

TEST_CASE("TextMatcher says which pattern is wrong, and why") {
  // Not closed, a back-reference, a look-ahead and a look-behind: the last
  // three are Perl features that RE2 leaves out.
  const char* const pattern = GENERATE("a(b", "(a)\\1", "a(?=b)", "(?<=a)b");
  CAPTURE(pattern);
  const std::vector<TextMatch> matches{{"fine", false}, {pattern, true}};

  const auto matcher = TextMatcher::create(matches);

  REQUIRE_FALSE(matcher.has_value());
  CHECK(matcher.error().index == 1U);
  CHECK(matcher.error().error.code == base::ERROR_CODE_INVALID_ARGUMENT);
  CHECK(matcher.error().error.message.starts_with("invalid pattern: "));
}

TEST_CASE("TextMatcher stays quick where backtracking would not end") {
  const TextMatcher matcher = matcherOf("(a+)+$");
  const std::string text = std::string(size_t{64} * 1024U, 'a') + "!";

  const auto start = std::chrono::steady_clock::now();
  const bool found = matcher.matchesAny(text);

  CHECK_FALSE(found);
  CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(2));
}

TEST_CASE("TextMatcher still answers when the patterns cannot be joined") {
  std::vector<TextMatch> matches;
  matches.reserve(20U);
  for (uint32_t number = 0U; number < 20U; ++number) {
    matches.push_back({"word" + std::to_string(number) + "[a-z]{20}end", true});
  }
  // Enough for each pattern by itself, and too little for all as one.
  const auto matcher = TextMatcher::create(matches, size_t{16} * 1024U);
  REQUIRE(matcher.has_value());
  const std::string text = "a WORD7abcdefghijklmnopqrstEND here";

  CHECK(matcher->matchesAny(text));
  CHECK(foundIn(*matcher, text) == std::vector<size_t>{7U});
  CHECK_FALSE(matcher->matchesAny("word7 end"));
  CHECK(foundIn(*matcher, "word7 end").empty());
}

TEST_CASE("TextMatchers of different threads work at the same time") {
  std::atomic<uint32_t> found = 0U;
  std::vector<std::thread> threads;
  threads.reserve(4U);
  for (uint32_t thread = 0U; thread < 4U; ++thread) {
    threads.emplace_back([&found] {
      const std::vector<TextMatch> matches{{"number (\\d+)7 ", true}};
      const auto matcher = TextMatcher::create(matches);
      for (uint32_t number = 0U; matcher && number < 2000U; ++number) {
        const std::string text = "NUMBER " + std::to_string(number) + " ";
        if (matcher->matchesAny(text)) {
          ++found;
        }
      }
    });
  }
  for (std::thread& thread : threads) {
    thread.join();
  }

  // 17, 27, ..., 1997 in each thread.
  CHECK(found == 4U * 199U);
}

}  // namespace
}  // namespace iv::logcat
