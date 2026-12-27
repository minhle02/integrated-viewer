#include <catch2/catch_test_macros.hpp>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "iv/logcat/core/TextFinder.h"

namespace iv::logcat {
namespace {

// The parts of a text a pattern is found in.
std::vector<std::string> found(const TextMatch& i_match,
                               const std::string_view i_text) {
  const auto finder = TextFinder::create(i_match);
  if (!finder) {
    throw std::logic_error("invalid pattern");
  }
  std::vector<MatchSpan> spans;
  finder->find(i_text, spans);
  std::vector<std::string> parts;
  parts.reserve(spans.size());
  for (const MatchSpan& span : spans) {
    parts.emplace_back(i_text.substr(span.offset, span.length));
  }
  return parts;
}

using Parts = std::vector<std::string>;

TEST_CASE("Every place a pattern is found is given, in order") {
  REQUIRE(found({"out", false}, "timeout, TimeOut, outer") ==
          Parts{"out", "out"});
  REQUIRE(found({"out", true}, "timeout, TimeOut, outer") ==
          Parts{"out", "Out", "out"});
  REQUIRE(found({"a+", false}, "aaa b aa") == Parts{"aaa", "aa"});
  REQUIRE(found({"x", false}, "nothing").empty());
}

TEST_CASE("Matches of nothing are left out, also in Korean text") {
  REQUIRE(found({"z*", false}, "화면 ready").empty());
  REQUIRE(found({"화면|ready", false}, "화면 ready") == Parts{"화면", "ready"});
}

TEST_CASE("No more than a screenful of places is looked for") {
  REQUIRE(found({"a", false}, std::string(200U, 'a')).size() ==
          TextFinder::MOST);
}

TEST_CASE("A pattern that is not right is refused") {
  REQUIRE(!TextFinder::create({"(", false}).has_value());
}

TEST_CASE("Each match says where its capture groups are") {
  const auto finder = TextFinder::create({"took (\\d+)ms( late)?", true});
  REQUIRE(finder);
  std::vector<GroupMatch> matches;
  finder->findGroups("Took 5ms late, took 12ms", 0U, matches);

  REQUIRE(matches.size() == 2U);
  CHECK(matches[0].whole.length == 13U);
  REQUIRE(matches[0].groups.size() == 2U);
  REQUIRE(matches[0].groups[0]);
  CHECK(matches[0].groups[0]->offset == 5U);
  CHECK(matches[0].groups[1]);
  CHECK(matches[1].groups[0]->length == 2U);
  CHECK_FALSE(matches[1].groups[1]);

  matches.clear();
  finder->findGroups("Took 5ms late, took 12ms", 1U, matches);
  CHECK(matches.size() == 1U);
}

}  // namespace
}  // namespace iv::logcat
