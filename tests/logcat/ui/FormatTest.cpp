#include <catch2/catch_test_macros.hpp>

#include "iv/logcat/core/Filter.h"
#include "iv/logcat/core/LogLine.h"
#include "iv/logcat/ui/Format.h"

namespace iv::logcat {
namespace {

TEST_CASE("Counts have commas, and filters are summed up in words") {
  REQUIRE(Format::count(0U) == "0");
  REQUIRE(Format::count(999U) == "999");
  REQUIRE(Format::count(1000U) == "1,000");
  REQUIRE(Format::count(75'000'000U) == "75,000,000");
  Predicate when;
  REQUIRE(Format::conditions(when).empty());
  when.levels = (1U << LOG_LEVEL_WARNING) | (1U << LOG_LEVEL_ERROR);
  when.tag = TextMatch{"Gps", false};
  REQUIRE(Format::conditions(when) == "levels: W E, tag: Gps");
}

}  // namespace
}  // namespace iv::logcat
