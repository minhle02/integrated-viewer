#include <catch2/catch_test_macros.hpp>
#include <string>
#include <string_view>
#include <vector>

#include "iv/logcat/core/RegexGroups.h"

namespace iv::logcat {
namespace {

using Parts = std::vector<std::string>;

// The parts of a pattern that are its groups.
Parts groupsOf(const std::string_view i_pattern) {
  Parts parts;
  for (const MatchSpan& group : RegexGroups::of(i_pattern).groups) {
    parts.emplace_back(i_pattern.substr(group.offset, group.length));
  }
  return parts;
}

}  // namespace

TEST_CASE("RegexGroups: the capture groups, in the order of their '('") {
  CHECK(groupsOf("took (\\d+)ms in (\\w+)") == Parts{"(\\d+)", "(\\w+)"});
  CHECK(groupsOf("((a)b)c") == Parts{"((a)b)", "(a)"});
  CHECK(groupsOf("(?P<name>a)(?<other>b)") ==
        Parts{"(?P<name>a)", "(?<other>b)"});
  CHECK(groupsOf("(?:a)(?i)(b)") == Parts{"(b)"});
  CHECK_FALSE(RegexGroups::of("(a)").branched);
}

TEST_CASE("RegexGroups: a '(' that means itself starts no group") {
  CHECK(groupsOf("\\((a)\\)") == Parts{"(a)"});
  CHECK(groupsOf("[(](a)[])](b)") == Parts{"(a)", "(b)"});
  CHECK(groupsOf("[^](](a)") == Parts{"(a)"});
  CHECK(groupsOf("[[:alpha:](](a)") == Parts{"(a)"});
  CHECK(groupsOf("[\\](](a)") == Parts{"(a)"});
  CHECK(groupsOf("\\Q(x)\\E(a)") == Parts{"(a)"});
}

TEST_CASE("RegexGroups: plain branches are groups") {
  CHECK(groupsOf("App|Data") == Parts{"App", "Data"});
  CHECK(groupsOf("ANR in|com\\.foo|a b") ==
        Parts{"ANR in", "com\\.foo", "a b"});
  CHECK(RegexGroups::of("App|Data").branched == "(App)|(Data)");
}

TEST_CASE("RegexGroups: any other pattern has no groups") {
  for (const char* const pattern :
       {"App", "took \\d+|Data", "App.*|Data", "App||Data", "App|", "|App",
        "[ab]|c", "a{2}|b", "^a|b", "(?:App|Data)", "a\\|b", "(broken"}) {
    INFO(pattern);
    CHECK(groupsOf(pattern).empty());
    CHECK_FALSE(RegexGroups::of(pattern).branched);
  }
}

}  // namespace iv::logcat
