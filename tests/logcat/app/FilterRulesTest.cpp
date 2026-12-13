#include <catch2/catch_test_macros.hpp>

#include "iv/logcat/app/filters/FilterRules.h"
#include "iv/ui/RowStyle.h"

namespace iv::logcat {
namespace {

FilterItem itemOf(const FilterKind i_kind) {
  FilterItem item;
  item.filter.kind = i_kind;
  return item;
}

TEST_CASE("A color filter has a color, and a negative one none") {
  REQUIRE(FilterRules::normalized(itemOf(FILTER_KIND_COLOR)).color ==
          ui::MARK_COLOR_TEAL);
  FilterItem chosen = itemOf(FILTER_KIND_COLOR);
  chosen.color = ui::MARK_COLOR_PINK;
  REQUIRE(FilterRules::normalized(chosen).color == ui::MARK_COLOR_PINK);
  chosen.filter.kind = FILTER_KIND_NEGATIVE;
  REQUIRE_FALSE(FilterRules::normalized(chosen).color);
  REQUIRE_FALSE(FilterRules::normalized(itemOf(FILTER_KIND_POSITIVE)).color);
}

TEST_CASE("A filter that is on needs a condition") {
  FilterItem item = itemOf(FILTER_KIND_POSITIVE);
  REQUIRE(FilterRules::isBlank(item));
  item.filter.enabled = false;
  REQUIRE_FALSE(FilterRules::isBlank(item));
  item.filter.enabled = true;
  item.filter.when.levels = 1U << LOG_LEVEL_ERROR;
  REQUIRE_FALSE(FilterRules::isBlank(item));
  item.filter.when.levels = 0U;
  item.filter.when.message = TextMatch{"x", false};
  REQUIRE_FALSE(FilterRules::isBlank(item));
}

}  // namespace
}  // namespace iv::logcat
