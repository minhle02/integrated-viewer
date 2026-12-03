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

}  // namespace
}  // namespace iv::logcat
