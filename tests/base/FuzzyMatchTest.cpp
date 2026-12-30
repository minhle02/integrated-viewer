#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "iv/base/FuzzyMatch.h"

namespace iv::base {
namespace {

char folded(const char i_char) {
  return (i_char >= 'A' && i_char <= 'Z') ? static_cast<char>(i_char + 32)
                                          : i_char;
}

// The length of the longest common subsequence, from a full table.
size_t lcs(const std::string_view i_a, const std::string_view i_b) {
  std::vector<std::vector<size_t>> table(
      i_a.size() + 1U, std::vector<size_t>(i_b.size() + 1U, 0U));
  for (size_t i = 1U; i <= i_a.size(); ++i) {
    for (size_t j = 1U; j <= i_b.size(); ++j) {
      table[i][j] = folded(i_a[i - 1U]) == folded(i_b[j - 1U])
                        ? table[i - 1U][j - 1U] + 1U
                        : std::max(table[i - 1U][j], table[i][j - 1U]);
    }
  }
  return table[i_a.size()][i_b.size()];
}

// The smallest spread of the characters in order, by a check of all places.
// Slow, and plain.
std::optional<size_t> bruteSpread(const std::string_view i_value,
                                  const std::string_view i_chars) {
  std::optional<size_t> best;
  for (size_t first = 0U; first < i_value.size(); ++first) {
    if (folded(i_value[first]) != folded(i_chars[0])) {
      continue;
    }
    size_t count = 1U;
    size_t last = first;
    for (size_t at = first + 1U; at < i_value.size() && count < i_chars.size();
         ++at) {
      if (folded(i_value[at]) == folded(i_chars[count])) {
        ++count;
        last = at;
      }
    }
    if (count == i_chars.size()) {
      const size_t spread = last - first + 1U - i_chars.size();
      best = best ? std::min(*best, spread) : spread;
    }
  }
  return best;
}

using Names = std::vector<std::string>;

// Every match, without a limit.
std::vector<FuzzyHit> matched(const Names& i_names,
                              const std::string_view i_word) {
  const std::vector<std::string_view> names(i_names.begin(), i_names.end());
  return FuzzyMatch::match(i_word, names, names.size());
}

std::string marked(const std::string& i_value, const FuzzyHit& i_found) {
  std::string chars;
  for (const size_t mark : i_found.marks) {
    chars += i_value[mark];
  }
  return chars;
}

TEST_CASE("FuzzyMatch: the allowed distance grows with the query") {
  CHECK(FuzzyMatch::allowedDistance(1U) == 0U);
  CHECK(FuzzyMatch::allowedDistance(2U) == 0U);
  CHECK(FuzzyMatch::allowedDistance(3U) == 1U);
  CHECK(FuzzyMatch::allowedDistance(5U) == 1U);
  CHECK(FuzzyMatch::allowedDistance(6U) == 2U);
  CHECK(FuzzyMatch::allowedDistance(40U) == 2U);
  CHECK(FuzzyMatch::allowedSpread(6U) == 18U);
}

TEST_CASE("FuzzyMatch: an empty word matches nothing, and a limit cuts") {
  const Names list{"b", "a", "ab"};
  CHECK(matched(list, "").empty());
  const std::vector<std::string_view> names(list.begin(), list.end());
  const auto found = FuzzyMatch::match("a", names, 1U);
  REQUIRE(found.size() == 1U);
  CHECK(found[0].index == 1U);
  CHECK(FuzzyMatch::match("a", names, 9U).size() == 2U);
}

TEST_CASE("FuzzyMatch: initials match, with no regard to case") {
  const Names list{"WindowManager", "ActivityManager"};
  const auto found = matched(list, "actmgr");
  REQUIRE(found.size() == 1U);
  CHECK(found[0].index == 1U);
  CHECK(found[0].distance == 0U);
  CHECK(found[0].spread == 9U);
  CHECK(found[0].marks == std::vector<size_t>{0U, 1U, 6U, 8U, 12U, 14U});
  CHECK(marked(list[1], found[0]) == "ActMgr");
  CHECK(matched(list, "ACTMGR").size() == 1U);
}

TEST_CASE("FuzzyMatch: a typo of the query gives distance 1") {
  const Names list{"ActivityManager"};
  auto found = matched(list, "ActivityMnaager");
  REQUIRE(found.size() == 1U);
  CHECK(found[0].distance == 1U);
  found = matched(list, "ActvtyMangr");
  REQUIRE(found.size() == 1U);
  CHECK(found[0].distance == 0U);
}

TEST_CASE("FuzzyMatch: a short query allows fewer typos") {
  const Names list{"abcdef"};
  // 2 characters: no typo.
  CHECK(matched(list, "az").empty());
  CHECK(matched(list, "ab").size() == 1U);
  // 3 to 5 characters: one typo.
  CHECK(matched(list, "abz").size() == 1U);
  CHECK(matched(list, "azz").empty());
  // 6 characters: two typos, and not three.
  CHECK(matched(list, "abczzf").size() == 1U);
  CHECK(matched(list, "abzzzz").empty());
  const auto found = matched(list, "abczzf");
  CHECK(found[0].distance == 2U);
}

TEST_CASE("FuzzyMatch: the order is distance, spread, then the list") {
  const Names list{"xmxxxxgxxxr", "xmxgxr", "xxmgr", "xxmgr", "mgx"};
  const auto found = matched(list, "mgr");
  REQUIRE(found.size() == 5U);
  // Distance 0 first: spread 0, 0, 2, 7. Then the typo: "mgx" has distance 1.
  CHECK(found[0].index == 2U);
  CHECK(found[0].spread == 0U);
  CHECK(found[1].index == 3U);
  CHECK(found[1].spread == 0U);
  CHECK(found[2].index == 1U);
  CHECK(found[2].spread == 2U);
  CHECK(found[3].index == 0U);
  CHECK(found[3].spread == 7U);
  CHECK(found[4].index == 4U);
  CHECK(found[4].distance == 1U);
}

TEST_CASE("FuzzyMatch: the marks are on the tightest place") {
  const Names list{"xmxgxr-mgr"};
  const auto found = matched(list, "mgr");
  REQUIRE(found.size() == 1U);
  CHECK(found[0].spread == 0U);
  CHECK(found[0].marks == std::vector<size_t>{7U, 8U, 9U});
}

TEST_CASE("FuzzyMatch: the spread limit is 3 times the query") {
  // m, 9 other characters, g, r: spread 9 for the query of 3 is allowed.
  const Names list{"m" + std::string(9U, 'x') + "gr",
                   "m" + std::string(10U, 'x') + "gr"};
  const auto found = matched(list, "mgr");
  REQUIRE(found.size() == 1U);
  CHECK(found[0].index == 0U);
  CHECK(found[0].spread == 9U);
}

TEST_CASE("FuzzyMatch: a long value with the query far apart is not shown") {
  const Names list{"a" + std::string(200U, 'x') + "b" + std::string(200U, 'y') +
                   "c"};
  CHECK(matched(list, "abc").empty());
}

TEST_CASE("FuzzyMatch: the typo is not counted for the spread") {
  const Names list{"m" + std::string(20U, 'x') + "mgr"};
  const auto found = matched(list, "mgrz");
  REQUIRE(found.size() == 1U);
  CHECK(found[0].distance == 1U);
  CHECK(found[0].spread == 0U);
  CHECK(found[0].marks == std::vector<size_t>{21U, 22U, 23U});
}

TEST_CASE("FuzzyMatch: random pairs agree with a full table and a check") {
  const uint32_t seed = GENERATE(range(0U, 30U));
  CAPTURE(seed);
  std::mt19937 random(seed);
  const std::string letters = "abcAB";
  const auto word = [&](const size_t i_length) {
    std::string text;
    for (size_t at = 0U; at < i_length; ++at) {
      text += letters[random() % letters.size()];
    }
    return text;
  };
  for (size_t round = 0U; round < 100U; ++round) {
    const std::string query = word(1U + random() % 8U);
    const std::string value = word(random() % 20U);
    const Names list{value};
    const auto found = matched(list, query);
    const size_t distance = query.size() - lcs(query, value);
    CAPTURE(query, value);
    if (distance > FuzzyMatch::allowedDistance(query.size())) {
      CHECK(found.empty());
      continue;
    }
    if (found.empty()) {
      // Only the spread limit hides a value with a good distance.
      continue;
    }
    REQUIRE(found.size() == 1U);
    CHECK(found[0].distance == distance);
    // The marked characters are in the value, in order, and are the query
    // without its typos.
    REQUIRE(found[0].marks.size() == query.size() - distance);
    CHECK(std::ranges::is_sorted(found[0].marks, std::ranges::less_equal{}));
    const std::string chars = marked(value, found[0]);
    CHECK(lcs(chars, query) == chars.size());
    // The window search agrees with a check of all places.
    CHECK(bruteSpread(value, chars) == std::optional<size_t>{found[0].spread});
  }
}

}  // namespace
}  // namespace iv::base
