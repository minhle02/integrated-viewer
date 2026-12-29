#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <string>
#include <vector>

#include "iv/logcat/app/RecentMatch.h"

// How a value matches is FuzzyMatch's, which has tests of its own.

namespace iv::logcat {
namespace {

TEST_CASE("RecentMatch: an empty query gives all values, newest first") {
  const RecentValues list{"b", "a", "c"};
  const auto found = RecentMatch::suggest(list, "");
  REQUIRE(found.size() == 3U);
  for (size_t at = 0U; at < found.size(); ++at) {
    CHECK(found[at].index == at);
    CHECK(found[at].distance == 0U);
    CHECK(found[at].marks.empty());
  }
}

TEST_CASE("RecentMatch: initials match, with no regard to case") {
  const RecentValues list{"WindowManager", "ActivityManager"};
  const auto found = RecentMatch::suggest(list, "actmgr");
  REQUIRE(found.size() == 1U);
  CHECK(found[0].index == 1U);
  CHECK(found[0].distance == 0U);
  CHECK(found[0].spread == 9U);
  CHECK(found[0].marks == std::vector<size_t>{0U, 1U, 6U, 8U, 12U, 14U});
  CHECK(RecentMatch::suggest(list, "ACTMGR").size() == 1U);
}

TEST_CASE("RecentMatch: the order is distance, spread, then newest first") {
  const RecentValues list{"xmxxxxgxxxr", "xmxgxr", "xxmgr", "xxmgr", "mgx"};
  const auto found = RecentMatch::suggest(list, "mgr");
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

}  // namespace
}  // namespace iv::logcat
