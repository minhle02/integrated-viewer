#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "iv/logcat/core/PatternPlan.h"
#include "iv/logcat/core/TextMatcher.h"

namespace iv::logcat {
namespace {

PatternPlan planOf(const std::string& i_pattern,
                   const bool i_ignoreCase = false) {
  return PatternPlan::of(TextMatch{i_pattern, i_ignoreCase});
}

// The engine's matcher for a pattern, the oracle.
TextMatcher engineOf(const TextMatch& i_match) {
  auto matcher = TextMatcher::create(std::span(&i_match, 1U));
  REQUIRE(matcher.has_value());
  return std::move(*matcher);
}

bool engineMatches(const TextMatch& i_match, const std::string_view i_text) {
  return engineOf(i_match).matchesAny(i_text);
}

bool isWordChar(const char i_char) {
  return (i_char >= '0' && i_char <= '9') || (i_char >= 'a' && i_char <= 'z') ||
         (i_char >= 'A' && i_char <= 'Z') || i_char == '_';
}

char lower(const char i_char) {
  return i_char >= 'A' && i_char <= 'Z' ? static_cast<char>(i_char + 32)
                                        : i_char;
}

std::string lowered(const std::string_view i_text) {
  std::string text(i_text);
  std::ranges::transform(text, text.begin(), lower);
  return text;
}

bool isAsciiText(const std::string_view i_text) {
  return std::ranges::all_of(i_text, [](const char i_char) {
    return static_cast<uint8_t>(i_char) < 0x80U;
  });
}

// What a PLAN_LITERALS plan says of a text, written the plain way.
bool literalsMatch(const PatternPlan& i_plan, const std::string_view i_text) {
  for (const PlanLiteral& literal : i_plan.literals()) {
    for (size_t at = 0U; at + literal.bytes.size() <= i_text.size(); ++at) {
      bool same = true;
      for (size_t index = 0U; index < literal.bytes.size() && same; ++index) {
        const char got = i_text[at + index];
        const char want = literal.bytes[index];
        same = literal.caseless ? lower(got) == lower(want) : got == want;
      }
      if (!same) {
        continue;
      }
      const auto boundaryAt = [&i_text](const size_t i_at) {
        const bool before = i_at > 0U && isWordChar(i_text[i_at - 1U]);
        const bool after = i_at < i_text.size() && isWordChar(i_text[i_at]);
        return before != after;
      };
      if ((!literal.boundaryBefore || boundaryAt(at)) &&
          (!literal.boundaryAfter || boundaryAt(at + literal.bytes.size()))) {
        return true;
      }
    }
  }
  return false;
}

struct Expected {
  const char* pattern;
  std::vector<const char*> bytes;
};

}  // namespace

TEST_CASE("PatternPlan: patterns of literals only") {
  const std::vector<Expected> cases = {
      {"timeout", {"timeout"}},
      {"activity|data|error", {"activity", "data", "error"}},
      // What SearchPattern::literal writes for text with punctuation.
      {"\\#a1f", {"#a1f"}},
      {"a\\.b\\-c", {"a.b-c"}},
      {"foo\\ bar", {"foo bar"}},
      {"a\\|b", {"a|b"}},
      {"a\\\\b", {"a\\b"}},
      {"a_b", {"a_b"}},
      {"ActivityManager: Start", {"ActivityManager: Start"}},
      {"#x/y,z;w<1>~'\"%&=@!`", {"#x/y,z;w<1>~'\"%&=@!`"}},
      {"caf\xC3\xA9", {"caf\xC3\xA9"}},  // not caseless, so bytes are exact
  };
  for (const Expected& expected : cases) {
    CAPTURE(expected.pattern);
    const PatternPlan plan = planOf(expected.pattern);
    REQUIRE(plan.kind() == PLAN_LITERALS);
    REQUIRE(plan.literals().size() == expected.bytes.size());
    for (size_t index = 0U; index < expected.bytes.size(); ++index) {
      CHECK(plan.literals()[index].bytes == expected.bytes[index]);
      CHECK_FALSE(plan.literals()[index].caseless);
      CHECK_FALSE(plan.literals()[index].boundaryBefore);
      CHECK_FALSE(plan.literals()[index].boundaryAfter);
    }
    CHECK_FALSE(plan.needsAsciiText());
  }
}

TEST_CASE("PatternPlan: case and word boundaries are kept for each literal") {
  const PatternPlan inside = planOf("(?i)Foo|bar");
  REQUIRE(inside.kind() == PLAN_LITERALS);
  CHECK(inside.literals()[0].caseless);
  CHECK(inside.literals()[1].caseless);
  CHECK(planOf("foo", true).literals()[0].caseless);

  const PatternPlan words = planOf("\\bfoo\\b|\\bbar|baz\\b|qux");
  REQUIRE(words.kind() == PLAN_LITERALS);
  REQUIRE(words.literals().size() == 4U);
  CHECK(words.literals()[0].boundaryBefore);
  CHECK(words.literals()[0].boundaryAfter);
  CHECK(words.literals()[1].boundaryBefore);
  CHECK_FALSE(words.literals()[1].boundaryAfter);
  CHECK_FALSE(words.literals()[2].boundaryBefore);
  CHECK(words.literals()[2].boundaryAfter);
  CHECK_FALSE(words.literals()[3].boundaryBefore);
  CHECK_FALSE(words.literals()[3].boundaryAfter);
}

TEST_CASE("PatternPlan: what is more than literals is not a literal plan") {
  const std::vector<std::string> patterns = {
      "a.b",
      "a+",
      "a*",
      "a?",
      "(ab)",
      "[ab]",
      "a{2}",
      "^a",
      "a$",
      "\\d",
      "a\\db",
      "\\w+",
      "a||b",
      "|a",
      "a|",
      "",
      "\\b",
      "\\b\\b",
      "(?s)a",
      "a(?i)b",
      "\\_",
      "\\n",
      "x\\",
      "a\\bc",
      "(?i)",
      "(?i)|a",
      "a\\x41",
      "\\Qab\\E",
      "a\\.\\",
      // More literals than the plan takes.
      "a1|a2|a3|a4|a5|a6|a7|a8|a9",
      // A caseless literal of a letter beyond ASCII, which the engine folds.
      "(?i)caf\xC3\xA9",
  };
  for (const std::string& pattern : patterns) {
    CAPTURE(pattern);
    CHECK(planOf(pattern).kind() != PLAN_LITERALS);
  }
  // Eight literals are taken.
  CHECK(planOf("a1|a2|a3|a4|a5|a6|a7|a8").kind() == PLAN_LITERALS);
}

TEST_CASE("PatternPlan: where the engine may fold onto letters beyond ASCII") {
  // Only `s` and `k`, and only where the case is ignored.
  CHECK(planOf("(?i)sky").needsAsciiText());
  CHECK(planOf("sky", true).needsAsciiText());
  CHECK(planOf("(?i)abc|xyk").needsAsciiText());
  CHECK_FALSE(planOf("(?i)abc").needsAsciiText());
  CHECK_FALSE(planOf("sky").needsAsciiText());
  CHECK_FALSE(planOf("\\bsky\\b").needsAsciiText());
  // The same for a pattern that needs atoms.
  CHECK(planOf("(?i)skip.*error").needsAsciiText());
  CHECK(planOf("skip.*error", true).needsAsciiText());
  CHECK_FALSE(planOf("skip.*error").needsAsciiText());
  CHECK_FALSE(planOf("(?i)abc.*def").needsAsciiText());
}

TEST_CASE("PatternPlan: atoms of patterns that need some literals") {
  const PatternPlan plan = planOf("connect\\w+ timeout");
  REQUIRE(plan.kind() == PLAN_PREFILTER);
  REQUIRE_FALSE(plan.atoms().empty());
  for (const std::string& atom : plan.atoms()) {
    CAPTURE(atom);
    CHECK(atom.size() >= static_cast<size_t>(PatternPlan::SHORTEST_ATOM));
    CHECK(atom == lowered(atom));
    CHECK(isAsciiText(atom));
  }
  const auto indexOf = [&plan](const std::string_view i_atom) {
    const auto found = std::ranges::find(plan.atoms(), i_atom);
    REQUIRE(found != plan.atoms().end());
    return static_cast<int>(found - plan.atoms().begin());
  };
  const int connect = indexOf("connect");
  const int timeout = indexOf(" timeout");
  // Both are needed.
  CHECK(plan.potentialMatch(std::vector{connect, timeout}));
  CHECK_FALSE(plan.potentialMatch(std::vector{connect}));
  CHECK_FALSE(plan.potentialMatch(std::vector{timeout}));
  CHECK_FALSE(plan.potentialMatch({}));
}

TEST_CASE("PatternPlan: an alternation of regular expressions needs any") {
  const PatternPlan plan = planOf("hello.+|worl+d");
  REQUIRE(plan.kind() == PLAN_PREFILTER);
  const auto indexOf = [&plan](const std::string_view i_atom) {
    const auto found = std::ranges::find(plan.atoms(), i_atom);
    REQUIRE(found != plan.atoms().end());
    return static_cast<int>(found - plan.atoms().begin());
  };
  CHECK(plan.potentialMatch(std::vector{indexOf("hello")}));
  CHECK(plan.potentialMatch(std::vector{indexOf("wor")}));
  CHECK_FALSE(plan.potentialMatch({}));
}

TEST_CASE("PatternPlan: a branch with no atom takes the whole alternation") {
  // "wo" and "ld" are shorter than an atom may be, so one branch can match a
  // text with none of the atoms of the other, and nothing can be ruled out.
  const PatternPlan plan = planOf("hello.+|wor+ld");
  CHECK(plan.kind() == PLAN_REGEX);
}

TEST_CASE("PatternPlan: atoms shorter than the least are not used") {
  // The two bytes of one letter beyond ASCII are too few; "caf" is not.
  const PatternPlan plan = planOf("caf.\xC3\xA9+");
  REQUIRE(plan.kind() == PLAN_PREFILTER);
  REQUIRE(plan.atoms().size() == 1U);
  CHECK(plan.atoms()[0] == "caf");
}

TEST_CASE("PatternPlan: a pattern with nothing to look for is the engine's") {
  for (const char* const pattern :
       {"\\d+", ".*", "a.b", "[0-9]{3}", "ab.", "x+y?",
        // The atoms are not of ASCII.
        "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E.+"}) {
    CAPTURE(pattern);
    const PatternPlan plan = planOf(pattern);
    CHECK(plan.kind() == PLAN_REGEX);
    CHECK(plan.atoms().empty());
    CHECK(plan.potentialMatch({}));  // nothing is ruled out
  }
  // A pattern the engine does not accept.
  CHECK(planOf("(unclosed").kind() == PLAN_REGEX);
}

namespace {

// Pieces of text: ASCII, and the letters the engine folds beyond it (U+017F,
// U+212A), and others that it folds, and some that it does not.
constexpr std::array<const char*, 22> PIECES = {"a",
                                                "b",
                                                "A",
                                                "B",
                                                "k",
                                                "K",
                                                "s",
                                                "S",
                                                "_",
                                                " ",
                                                ".",
                                                "-",
                                                "#",
                                                "1",
                                                "ab",
                                                "\xC3\xA9",
                                                "\xE6\x97\xA5",
                                                "\xC5\xBF",
                                                "\xE2\x84\xAA",
                                                "\xC3\x89",
                                                "sk",
                                                "k "};

std::string randomText(std::mt19937& o_random, const bool i_ascii) {
  std::string text;
  const size_t count = o_random() % 12U;
  for (size_t index = 0U; index < count; ++index) {
    const char* piece = PIECES[o_random() % PIECES.size()];
    if (i_ascii && !isAsciiText(piece)) {
      piece = "a";
    }
    text += piece;
  }
  return text;
}

}  // namespace

TEST_CASE(
    "PatternPlan: the folding the engine does and a search of ASCII does not") {
  // U+017F is a long s and U+212A the Kelvin sign: the engine folds them onto
  // `s` and `k` where the case is ignored, and says it needs ASCII text there.
  const std::string longS = "\xC5\xBFk";
  const std::string kelvin = "s\xE2\x84\xAA";
  const TextMatch match{"(?i)sk", false};
  const PatternPlan plan = PatternPlan::of(match);
  REQUIRE(plan.kind() == PLAN_LITERALS);
  CHECK(plan.needsAsciiText());
  for (const std::string& text : {longS, kelvin}) {
    CAPTURE(text);
    CHECK(engineMatches(match, text));
    CHECK_FALSE(literalsMatch(plan, text));
  }
  CHECK(literalsMatch(plan, "xSKy"));

  // A pattern that needs atoms is ruled out in the same way, so it says it too.
  const TextMatch regex{"(?i)skip.*error", false};
  const PatternPlan prefilter = PatternPlan::of(regex);
  REQUIRE(prefilter.kind() == PLAN_PREFILTER);
  CHECK(prefilter.needsAsciiText());
  const std::string text = "\xC5\xBFkip an error";
  CHECK(engineMatches(regex, text));
  CHECK_FALSE(prefilter.potentialMatch({}));  // none of its atoms is found

  // Where the case counts, nothing is folded.
  CHECK_FALSE(engineMatches(TextMatch{"sk", false}, longS));
  CHECK_FALSE(PatternPlan::of(TextMatch{"sk", false}).needsAsciiText());
}

TEST_CASE("PatternPlan: a literal plan says what the engine says") {
  const uint32_t seed = GENERATE(range(0U, 80U));
  CAPTURE(seed);
  std::mt19937 random(seed);
  constexpr std::array<const char*, 10> WORDS = {
      "ab",   "AB",    "a\\.b", "k",        "sk",
      "\\#1", "a\\ b", "_a",    "\xC3\xA9", "b\\-a"};
  for (uint32_t round = 0U; round < 40U; ++round) {
    std::string pattern;
    const size_t words = 1U + random() % 3U;
    for (size_t index = 0U; index < words; ++index) {
      if (index > 0U) {
        pattern += '|';
      }
      pattern += random() % 4U == 0U ? "\\b" : "";
      pattern += WORDS[random() % WORDS.size()];
      pattern += random() % 4U == 0U ? "\\b" : "";
    }
    const bool ignoreCase = random() % 3U == 0U;
    if (random() % 3U == 0U) {
      pattern = "(?i)" + pattern;
    }
    CAPTURE(pattern, ignoreCase);
    const TextMatch match{pattern, ignoreCase};
    const PatternPlan plan = PatternPlan::of(match);
    // A caseless pattern with a letter beyond ASCII is the engine's.
    if (plan.kind() != PLAN_LITERALS) {
      continue;
    }
    const TextMatcher engineMatcher = engineOf(match);
    for (uint32_t text = 0U; text < 25U; ++text) {
      const bool ascii = text % 2U == 0U;
      const std::string subject = randomText(random, ascii);
      CAPTURE(subject);
      const bool engine = engineMatcher.matchesAny(subject);
      const bool plain = literalsMatch(plan, subject);
      if (isAsciiText(subject)) {
        // On ASCII the plan is the engine's answer.
        CHECK(plain == engine);
      } else if (plain != engine) {
        // Where they differ, the plan said so.
        CHECK(plan.needsAsciiText());
      }
    }
  }
}

TEST_CASE("PatternPlan: a prefilter rules out only what the engine does") {
  const uint32_t seed = GENERATE(range(0U, 40U));
  CAPTURE(seed);
  std::mt19937 random(seed);
  constexpr std::array<const char*, 12> PATTERNS = {"connect\\w+ timeout",
                                                    "foo.*bar",
                                                    "(abc|def)ghi",
                                                    "a+bcd",
                                                    "hello.+|wor+ld",
                                                    "(?i)skip.*error",
                                                    "x[yz]foo",
                                                    "^start .* end$",
                                                    "tim[eo]out",
                                                    "(?i)Warn(ing)?: .*fail",
                                                    "abc\\d+",
                                                    "\\bfoo.|bar\\b"};
  constexpr std::array<const char*, 20> WORDS = {
      "connect", "timeout", " ",    "foo",   "bar",   "abc",    "ghi",
      "hello",   "world",   "skip", "error", "ſkip",  "Warn",   ": ",
      "fail",    "start",   " end", "1",     "xyfoo", "timeout"};
  for (uint32_t round = 0U; round < 120U; ++round) {
    const char* const pattern = PATTERNS[round % PATTERNS.size()];
    const bool ignoreCase = random() % 4U == 0U;
    const TextMatch match{pattern, ignoreCase};
    const PatternPlan plan = PatternPlan::of(match);
    if (plan.kind() != PLAN_PREFILTER) {
      continue;
    }
    const TextMatcher engineMatcher = engineOf(match);
    for (uint32_t text = 0U; text < 25U; ++text) {
      std::string subject;
      const size_t count = 1U + random() % 6U;
      for (size_t index = 0U; index < count; ++index) {
        subject += WORDS[random() % WORDS.size()];
        subject += random() % 3U == 0U ? "ab12" : "";
      }
      if (random() % 4U == 0U) {
        subject += "\xE2\x84\xAA";  // U+212A
      }
      // The atoms found in it, ignoring the case of ASCII.
      const std::string folded = lowered(subject);
      std::vector<int> found;
      for (size_t atom = 0U; atom < plan.atoms().size(); ++atom) {
        if (folded.contains(plan.atoms()[atom])) {
          found.push_back(static_cast<int>(atom));
        }
      }
      CAPTURE(pattern, ignoreCase, subject);
      if (engineMatcher.matchesAny(subject) &&
          (isAsciiText(subject) || !plan.needsAsciiText())) {
        // What matches is not ruled out.
        CHECK(plan.potentialMatch(found));
      }
    }
  }
}

}  // namespace iv::logcat
