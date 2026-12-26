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

#include "iv/logcat/core/LiteralMatcher.h"
#include "iv/logcat/core/PatternPlan.h"
#include "iv/logcat/core/TextMatcher.h"
#include "support/Required.h"

namespace iv::logcat {
namespace {

PlanLiteral literal(std::string i_bytes, const bool i_caseless = false,
                    const bool i_before = false, const bool i_after = false) {
  PlanLiteral made;
  made.bytes = std::move(i_bytes);
  made.caseless = i_caseless;
  made.boundaryBefore = i_before;
  made.boundaryAfter = i_after;
  return made;
}

bool isWord(const char i_char) {
  return (i_char >= '0' && i_char <= '9') || (i_char >= 'a' && i_char <= 'z') ||
         (i_char >= 'A' && i_char <= 'Z') || i_char == '_';
}

char lower(const char i_char) {
  return i_char >= 'A' && i_char <= 'Z' ? static_cast<char>(i_char + 32)
                                        : i_char;
}

// Every hit, by the plain definition: where the literal's bytes are, with
// ASCII letters in either case if it is caseless, with its boundaries, and
// never where a '\n' is.
std::vector<LiteralHit> referenceHits(
    const std::vector<PlanLiteral>& i_literals, const std::string_view i_text) {
  std::vector<LiteralHit> hits;
  for (size_t index = 0U; index < i_literals.size(); ++index) {
    const PlanLiteral& one = i_literals[index];
    if (one.bytes.empty() || one.bytes.contains('\n')) {
      continue;
    }
    for (size_t at = 0U; at + one.bytes.size() <= i_text.size(); ++at) {
      bool same = true;
      for (size_t byte = 0U; byte < one.bytes.size() && same; ++byte) {
        same = one.caseless ? lower(i_text[at + byte]) == lower(one.bytes[byte])
                            : i_text[at + byte] == one.bytes[byte];
      }
      if (!same) {
        continue;
      }
      const auto wordAt = [&i_text](const size_t i_at) {
        return i_at < i_text.size() && isWord(i_text[i_at]);
      };
      const bool before = at > 0U && wordAt(at - 1U);
      const size_t end = at + one.bytes.size();
      if ((!one.boundaryBefore || before != wordAt(at)) &&
          (!one.boundaryAfter || wordAt(end - 1U) != wordAt(end))) {
        hits.push_back({at, end, index});
      }
    }
  }
  std::ranges::sort(
      hits, [](const LiteralHit& i_left, const LiteralHit& i_right) {
        return i_left.begin != i_right.begin ? i_left.begin < i_right.begin
                                             : i_left.literal < i_right.literal;
      });
  return hits;
}

std::vector<LiteralHit> allHits(const std::vector<PlanLiteral>& i_literals,
                                const std::string_view i_text) {
  const LiteralMatcher matcher(i_literals);
  LiteralMatcher::Scan scan = matcher.scan(i_text);
  std::vector<LiteralHit> hits;
  while (const auto hit = scan.next()) {
    hits.push_back(*hit);
  }
  return hits;
}

bool sameHit(const LiteralHit& i_left, const LiteralHit& i_right) {
  return i_left.begin == i_right.begin && i_left.end == i_right.end &&
         i_left.literal == i_right.literal;
}

void checkSame(const std::vector<LiteralHit>& i_got,
               const std::vector<LiteralHit>& i_want) {
  REQUIRE(i_got.size() == i_want.size());
  for (size_t index = 0U; index < i_got.size(); ++index) {
    CAPTURE(index, i_got[index].begin, i_want[index].begin);
    CHECK(sameHit(i_got[index], i_want[index]));
  }
}

// Pieces of text: words and bytes of every kind a literal is made of, newlines
// that end a line, and bytes beyond ASCII.
constexpr std::array<const char*, 24> PIECES = {
    "a",  "A",  "b",  "B",   "s",   "S",  "k",        "_",
    "1",  "9",  "@",  "`",   ".",   "-",  "#",        " ",
    "\n", "ab", "AB", "foo", "Foo", "ba", "\xC3\xA9", "\xE6\x97\xA5"};

std::string randomText(std::mt19937& o_random, const size_t i_pieces) {
  std::string text;
  for (size_t index = 0U; index < i_pieces; ++index) {
    text += PIECES[o_random() % PIECES.size()];
  }
  return text;
}

std::vector<PlanLiteral> randomLiterals(std::mt19937& o_random) {
  constexpr std::array<const char*, 14> BYTES = {"a", "A", "b",        "s", "k",
                                                 "_", "1", "@",        "`", ".",
                                                 "#", " ", "\xC3\xA9", "\n"};
  std::vector<PlanLiteral> literals;
  const size_t count = 1U + o_random() % 3U;
  for (size_t index = 0U; index < count; ++index) {
    std::string bytes;
    const size_t length = 1U + o_random() % 4U;
    for (size_t byte = 0U; byte < length; ++byte) {
      bytes += BYTES[o_random() % BYTES.size()];
    }
    literals.push_back(literal(std::move(bytes), o_random() % 2U == 0U,
                               o_random() % 3U == 0U, o_random() % 3U == 0U));
  }
  return literals;
}

}  // namespace

TEST_CASE(
    "LiteralMatcher: every hit, in order, as the plain definition has it") {
  const uint32_t seed = GENERATE(range(0U, 200U));
  CAPTURE(seed);
  std::mt19937 random(seed);
  for (uint32_t round = 0U; round < 30U; ++round) {
    const std::vector<PlanLiteral> literals = randomLiterals(random);
    const std::string text = randomText(random, random() % 40U);
    CAPTURE(round, text);
    checkSame(allHits(literals, text), referenceHits(literals, text));
  }
}

TEST_CASE(
    "LiteralMatcher: a big text, where the byte searched for is sampled") {
  const uint32_t seed = GENERATE(range(0U, 30U));
  CAPTURE(seed);
  std::mt19937 random(seed);
  // 16 KB and more: the bytes of a few places are counted, and each literal is
  // searched for by the one that is least often among them. A byte may be
  // missing from those places and still be in the text: the hits must be the
  // same whichever is chosen.
  for (uint32_t round = 0U; round < 6U; ++round) {
    std::string text = randomText(random, 14000U + random() % 4000U);
    // Words that are only in some places of the text.
    const std::string rare = "zQ#9_x";
    for (uint32_t place = 0U; place < 5U; ++place) {
      text.insert(random() % text.size(), rare);
    }
    REQUIRE(text.size() >= 16U * 1024U);
    std::vector<PlanLiteral> literals = randomLiterals(random);
    literals.push_back(literal(rare, random() % 2U == 0U));
    literals.push_back(literal("Q#9", true, random() % 2U == 0U, false));
    CAPTURE(round);
    checkSame(allHits(literals, text), referenceHits(literals, text));
  }
}

TEST_CASE("LiteralMatcher: going on from an offset") {
  const uint32_t seed = GENERATE(range(0U, 100U));
  CAPTURE(seed);
  std::mt19937 random(seed);
  for (uint32_t round = 0U; round < 20U; ++round) {
    const std::vector<PlanLiteral> literals = randomLiterals(random);
    const std::string text = randomText(random, 5U + random() % 40U);
    const std::vector<LiteralHit> everything = referenceHits(literals, text);
    const LiteralMatcher matcher(literals);
    LiteralMatcher::Scan scan = matcher.scan(text);

    // Some hits are taken, then the scan goes on from an offset, which does not
    // give back a hit that was passed.
    const size_t taken = random() % (everything.size() + 1U);
    for (size_t index = 0U; index < taken; ++index) {
      const auto hit = scan.next();
      REQUIRE(hit.has_value());
      CHECK(sameHit(testsupport::Required::of(hit), everything[index]));
    }
    const size_t offset = random() % (text.size() + 2U);
    scan.skipTo(offset);
    std::vector<LiteralHit> rest;
    while (const auto hit = scan.next()) {
      rest.push_back(*hit);
    }
    std::vector<LiteralHit> want;
    for (size_t index = taken; index < everything.size(); ++index) {
      if (everything[index].begin >= offset) {
        want.push_back(everything[index]);
      }
    }
    CAPTURE(round, text, taken, offset);
    checkSame(rest, want);
  }
}

TEST_CASE("LiteralMatcher: places and edges of a text") {
  const auto begins = [](const std::vector<PlanLiteral>& i_literals,
                         const std::string_view i_text) {
    std::vector<size_t> found;
    for (const LiteralHit& hit : allHits(i_literals, i_text)) {
      found.push_back(hit.begin);
    }
    return found;
  };
  using Begins = std::vector<size_t>;

  // Nothing, and less than the literal.
  CHECK(begins({literal("ab")}, "").empty());
  CHECK(begins({literal("ab")}, "a").empty());
  CHECK(begins({literal("ab")}, "ab") == Begins{0U});
  // At the start, at the end, and overlapping.
  CHECK(begins({literal("ab")}, "xxab") == Begins{2U});
  CHECK(begins({literal("aa")}, "aaaa") == Begins{0U, 1U, 2U});
  // Where the rare byte is the first, a middle one, the last.
  CHECK(begins({literal("#ab")}, "x#abx#ab") == Begins{1U, 5U});
  CHECK(begins({literal("ab#")}, "ab#ab") == Begins{0U});

  // Letters fold, other bytes do not, as "@" and "`" differ by 0x20 only.
  CHECK(begins({literal("sk", true)}, "sk Sk sK SK s k") ==
        Begins{0U, 3U, 6U, 9U});
  CHECK(begins({literal("SK", true)}, "sk") == Begins{0U});
  CHECK(begins({literal("a@", true)}, "A@ A`") == Begins{0U});
  CHECK(begins({literal("@", true)}, "`@") == Begins{1U});
  CHECK(begins({literal("sk", false)}, "sk Sk") == Begins{0U});
  // Bytes beyond ASCII are exact, in either mode.
  CHECK(begins({literal("\xC3\xA9")}, "caf\xC3\xA9 \xC3\x89") == Begins{3U});
  CHECK(begins({literal("caf\xC3\xA9")}, "caf\xC3\xA9") == Begins{0U});

  // A literal with a newline in it is never found: a hit does not cross lines.
  CHECK(begins({literal("o\nb")}, "foo\nbar").empty());
  CHECK(begins({literal("\n")}, "a\nb").empty());
  CHECK(begins({literal("ab"), literal("o\nb")}, "ab o\nb") == Begins{0U});
}

TEST_CASE("LiteralMatcher: boundaries of a word") {
  const auto begins = [](const PlanLiteral& i_literal,
                         const std::string_view i_text) {
    std::vector<size_t> found;
    for (const LiteralHit& hit : allHits({i_literal}, i_text)) {
      found.push_back(hit.begin);
    }
    return found;
  };
  using Begins = std::vector<size_t>;
  const PlanLiteral both = literal("foo", false, true, true);
  CHECK(begins(both, "foo") == Begins{0U});
  CHECK(begins(both, "a foo b") == Begins{2U});
  CHECK(begins(both, "afoo foob xfoox").empty());
  CHECK(begins(both, "foo_ _foo foo1").empty());
  CHECK(begins(both, "foo-foo.foo") == Begins{0U, 4U, 8U});
  // The end of a line is the end of a text, and so is its start.
  CHECK(begins(both, "x\nfoo\ny") == Begins{2U});
  CHECK(begins(both, "x\nfoo") == Begins{2U});
  CHECK(begins(both, "foo\nx") == Begins{0U});
  // Only the start, only the end.
  CHECK(begins(literal("foo", false, true, false), "foox xfoo foo") ==
        Begins{0U, 10U});
  CHECK(begins(literal("foo", false, false, true), "xfoo foox foo") ==
        Begins{1U, 10U});
  // A boundary before a character that is not of a word needs a word before
  // it, and one after it needs a word after.
  CHECK(begins(literal("#a", false, true, false), "x#a #a") == Begins{1U});
  CHECK(begins(literal("a#", false, false, true), "a#x a# a#b") ==
        Begins{0U, 7U});
}

TEST_CASE("LiteralMatcher: many literals, one text") {
  const std::vector<PlanLiteral> words = {literal("error", true),
                                          literal("data"), literal("timeout")};
  const LiteralMatcher matcher(words);
  CHECK(matcher.contains("a timeout b"));
  CHECK(matcher.contains("some ERROR"));
  CHECK(matcher.contains("data"));
  CHECK_FALSE(matcher.contains("DATA timeo ut"));
  CHECK_FALSE(matcher.contains(""));
  // The literal of each hit.
  LiteralMatcher::Scan scan = matcher.scan("data error timeout data");
  std::vector<size_t> literals;
  while (const auto hit = scan.next()) {
    literals.push_back(hit->literal);
  }
  CHECK(literals == std::vector<size_t>{1U, 0U, 2U, 1U});
  // Equal places: the lowest literal first.
  const std::vector<PlanLiteral> together = {literal("ab"), literal("abc"),
                                             literal("a")};
  const LiteralMatcher ties(together);
  LiteralMatcher::Scan same = ties.scan("abc");
  std::vector<size_t> order;
  while (const auto hit = same.next()) {
    CHECK(hit->begin == 0U);
    order.push_back(hit->literal);
  }
  CHECK(order == std::vector<size_t>{0U, 1U, 2U});
}

TEST_CASE(
    "LiteralMatcher: the lines of many that a pattern of literals matches") {
  const uint32_t seed = GENERATE(range(0U, 60U));
  CAPTURE(seed);
  std::mt19937 random(seed);
  constexpr std::array<const char*, 10> WORDS = {
      "ab", "AB", "a\\.b", "k", "sk", "\\#1", "a\\ b", "_a", "foo", "b\\-a"};
  for (uint32_t round = 0U; round < 25U; ++round) {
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
    const TextMatch match{pattern, ignoreCase};
    const PatternPlan plan = PatternPlan::of(match);
    if (plan.kind() != PLAN_LITERALS) {
      continue;
    }
    auto engine = TextMatcher::create(std::span(&match, 1U));
    REQUIRE(engine.has_value());
    const std::vector<PlanLiteral> literals(plan.literals().begin(),
                                            plan.literals().end());
    const LiteralMatcher matcher(literals);

    // Lines of ASCII text, joined by newlines as the messages of a block are.
    std::vector<std::string> lines;
    std::string joined;
    const size_t count = 1U + random() % 20U;
    for (size_t index = 0U; index < count; ++index) {
      std::string line;
      const size_t pieces = random() % 8U;
      for (size_t piece = 0U; piece < pieces; ++piece) {
        const char* part = PIECES[random() % PIECES.size()];
        if (std::string_view(part) == "\n" ||
            static_cast<uint8_t>(part[0]) >= 0x80U) {
          part = "a";
        }
        line += part;
      }
      joined += (index > 0U ? "\n" : "") + line;
      lines.push_back(std::move(line));
    }
    CAPTURE(pattern, ignoreCase, joined);

    // The lines with a hit, taking each line once: after a hit, on to the next.
    std::vector<bool> found(lines.size(), false);
    std::vector<size_t> starts;
    size_t at = 0U;
    for (const std::string& line : lines) {
      starts.push_back(at);
      at += line.size() + 1U;
    }
    LiteralMatcher::Scan scan = matcher.scan(joined);
    while (const auto hit = scan.next()) {
      const size_t line =
          static_cast<size_t>(std::ranges::upper_bound(starts, hit->begin) -
                              starts.begin()) -
          1U;
      found[line] = true;
      scan.skipTo(line + 1U < starts.size() ? starts[line + 1U]
                                            : joined.size());
    }
    for (size_t line = 0U; line < lines.size(); ++line) {
      CAPTURE(line, lines[line]);
      CHECK(found[line] == engine->matchesAny(lines[line]));
    }
  }
}

}  // namespace iv::logcat
