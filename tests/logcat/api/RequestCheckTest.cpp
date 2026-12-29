#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "iv/logcat/api/RequestCheck.h"
#include "iv/ports/FileRefs.h"

namespace iv::logcat {
namespace {
Filter filterOn(const FilterId i_id, const std::string& i_pattern) {
  Predicate when;
  when.message = TextMatch{i_pattern, false};
  return Filter{i_id, FILTER_KIND_NEGATIVE, true, when};
}

// A layer of one search filter, as the app makes it.
std::vector<Filter> searchFor(const std::string& i_pattern,
                              const bool i_ignoreCase = false) {
  Predicate when;
  when.line = TextMatch{i_pattern, i_ignoreCase};
  return {Filter{0U, FILTER_KIND_POSITIVE, true, when}};
}

TEST_CASE("RequestCheck passes requests that are right") {
  CHECK(RequestCheck::check(
            OpenFiles{ports::FileRefs::of(ports::VOLUME_ID_FILES, {"a.log"})})
            .has_value());
  CHECK(RequestCheck::check(FetchRows{uint64_t{0}, 10000U}).has_value());
  CHECK(RequestCheck::check(CloseSession{}).has_value());
}

TEST_CASE("RequestCheck rejects a request that cannot be right") {
  for (const Request& request :
       {Request{OpenFiles{}}, Request{FetchRows{uint64_t{0}, 0U}},
        Request{FetchRows{uint64_t{0}, 10001U}}}) {
    const auto checked = RequestCheck::check(request);
    REQUIRE_FALSE(checked.has_value());
    CHECK(checked.error().error.code == base::ERROR_CODE_INVALID_ARGUMENT);
  }
}

TEST_CASE("RequestCheck passes a layer that is right") {
  Filter blankButOff{2U, FILTER_KIND_POSITIVE, false, {}};

  CHECK(RequestCheck::check(SetLayer{LAYER_FILTERS, {}, LAYER_EXTENT_ALL})
            .has_value());  // no filters at all
  CHECK(RequestCheck::check(SetLayer{LAYER_FILTERS,
                                     {filterOn(1U, "a"), blankButOff},
                                     LAYER_EXTENT_ALL})
            .has_value());
  CHECK(RequestCheck::check(
            SetLayer{LAYER_QUICK, {filterOn(0U, "a")}, LAYER_EXTENT_ALL})
            .has_value());
  CHECK(RequestCheck::check(
            SetLayer{LAYER_SEARCH, searchFor("a|b", true), LAYER_EXTENT_SHOWN})
            .has_value());
}

TEST_CASE("RequestCheck checks a search and the fetch of its results") {
  const auto empty = RequestCheck::check(
      SetLayer{LAYER_SEARCH, searchFor(""), LAYER_EXTENT_SHOWN});
  const auto invalid = RequestCheck::check(
      SetLayer{LAYER_SEARCH, searchFor("("), LAYER_EXTENT_SHOWN});
  const auto noRows =
      RequestCheck::check(FetchRows{uint64_t{0}, 0U, 0U, PANEL_SEARCH});
  const auto tooMany =
      RequestCheck::check(FetchRows{uint64_t{0}, 10001U, 0U, PANEL_SEARCH});

  for (const auto* const rejected : {&empty, &invalid, &noRows, &tooMany}) {
    REQUIRE_FALSE(rejected->has_value());
    CHECK(rejected->error().error.code == base::ERROR_CODE_INVALID_ARGUMENT);
  }
  // The search is not a filter of the list: none is named.
  CHECK_FALSE(invalid.error().filterId.has_value());

  CHECK(RequestCheck::check(FetchRows{uint64_t{0}, 10000U, 0U, PANEL_SEARCH})
            .has_value());
  CHECK(RequestCheck::check(SetLayer{LAYER_SEARCH, {}, LAYER_EXTENT_ALL})
            .has_value());
}

TEST_CASE("RequestCheck rejects a layer or a panel there is not") {
  const auto layer =
      RequestCheck::check(SetLayer{LAYER_MAX, {}, LAYER_EXTENT_ALL});
  const auto extent = RequestCheck::check(
      SetLayer{LAYER_QUICK, {}, static_cast<LayerExtent>(LAYER_EXTENT_MAX)});
  const auto rows = RequestCheck::check(
      FetchRows{uint64_t{0}, 1U, 0U, static_cast<Panel>(PANEL_MAX)});
  const auto copy = RequestCheck::check(
      FetchCopy{static_cast<Panel>(PANEL_MAX), {{0U, 1U}}, 1U});

  for (const auto* const rejected : {&layer, &extent}) {
    REQUIRE_FALSE(rejected->has_value());
    CHECK(rejected->error().error.code == base::ERROR_CODE_INVALID_ARGUMENT);
  }
  REQUIRE_FALSE(rows.has_value());
  REQUIRE_FALSE(copy.has_value());
}

TEST_CASE("RequestCheck checks the rows of a copy") {
  const auto copy = [](std::vector<RowSpan> i_spans) {
    return RequestCheck::check(FetchCopy{PANEL_LOG, std::move(i_spans), 1U})
        .has_value();
  };
  CHECK(copy({{0U, 10000U}}));
  CHECK(copy({{0U, 5U}, {5U, 1U}, {90U, 4000U}}));
  CHECK_FALSE(copy({}));
  CHECK_FALSE(copy({{3U, 0U}}));
  CHECK_FALSE(copy({{0U, 5U}, {4U, 1U}}));           // one over another
  CHECK_FALSE(copy({{9U, 1U}, {2U, 1U}}));           // out of order
  CHECK_FALSE(copy({{0U, 6000U}, {9000U, 4001U}}));  // too many
}

TEST_CASE("RequestCheck counts a pid or tid pattern as a condition") {
  Predicate pid;
  pid.pid = TextMatch{"12", false};
  Predicate tid;
  tid.tid = TextMatch{"12", false};
  Predicate bad;
  bad.tid = TextMatch{"(", false};

  CHECK(RequestCheck::check(
            SetLayer{LAYER_FILTERS,
                     {Filter{1U, FILTER_KIND_NEGATIVE, true, pid},
                      Filter{2U, FILTER_KIND_NEGATIVE, true, tid}},
                     LAYER_EXTENT_ALL})
            .has_value());
  const auto rejected = RequestCheck::check(
      SetLayer{LAYER_FILTERS,
               {Filter{3U, FILTER_KIND_NEGATIVE, true, bad}},
               LAYER_EXTENT_ALL});

  REQUIRE_FALSE(rejected.has_value());
  CHECK(rejected.error().filterId == std::optional<FilterId>(3U));
}

TEST_CASE("RequestCheck rejects a layer with a color filter, on or off") {
  Filter color = filterOn(5U, "a");
  color.kind = FILTER_KIND_COLOR;
  Filter off = color;
  off.id = 6U;
  off.enabled = false;

  const auto on = RequestCheck::check(
      SetLayer{LAYER_FILTERS, {filterOn(1U, "a"), color}, LAYER_EXTENT_ALL});
  const auto disabled =
      RequestCheck::check(SetLayer{LAYER_FILTERS, {off}, LAYER_EXTENT_ALL});

  REQUIRE_FALSE(on.has_value());
  CHECK(on.error().filterId == std::optional<FilterId>(5U));
  CHECK(on.error().error.code == base::ERROR_CODE_INVALID_ARGUMENT);
  REQUIRE_FALSE(disabled.has_value());
  CHECK(disabled.error().filterId == std::optional<FilterId>(6U));
}

TEST_CASE("RequestCheck rejects a wrong layer and names the filter") {
  const Filter blank{4U, FILTER_KIND_NEGATIVE, true, {}};
  Predicate badQuick;
  badQuick.tag = TextMatch{"(", false};

  const auto noCondition = RequestCheck::check(
      SetLayer{LAYER_FILTERS, {filterOn(1U, "a"), blank}, LAYER_EXTENT_ALL});
  const auto badPattern = RequestCheck::check(SetLayer{
      LAYER_FILTERS, {filterOn(1U, "a"), filterOn(2U, "(")}, LAYER_EXTENT_ALL});
  const auto repeated = RequestCheck::check(SetLayer{
      LAYER_FILTERS, {filterOn(3U, "a"), filterOn(3U, "b")}, LAYER_EXTENT_ALL});
  const auto quick = RequestCheck::check(
      SetLayer{LAYER_QUICK,
               {Filter{0U, FILTER_KIND_POSITIVE, true, badQuick}},
               LAYER_EXTENT_ALL});

  REQUIRE_FALSE(noCondition.has_value());
  CHECK(noCondition.error().filterId == std::optional<FilterId>(4U));
  REQUIRE_FALSE(badPattern.has_value());
  CHECK(badPattern.error().filterId == std::optional<FilterId>(2U));
  CHECK(badPattern.error().error.code == base::ERROR_CODE_INVALID_ARGUMENT);
  REQUIRE_FALSE(repeated.has_value());
  CHECK(repeated.error().filterId == std::optional<FilterId>(3U));
  REQUIRE_FALSE(quick.has_value());
  CHECK_FALSE(quick.error().filterId.has_value());
}

TEST_CASE("RequestCheck of the scans") {
  CHECK(RequestCheck::check(CountLinesByTag{1U, TAG_COUNT_ID_TID}).has_value());
  CHECK_FALSE(
      RequestCheck::check(CountLinesByTag{1U, TAG_COUNT_ID_MAX}).has_value());

  FindLines find{1U, {}, 10000U};
  CHECK_FALSE(RequestCheck::check(find).has_value());  // no condition
  find.where.tag = TextMatch{"^a$", false};
  CHECK(RequestCheck::check(find).has_value());
  find.limit = 10001U;
  CHECK_FALSE(RequestCheck::check(find).has_value());
  find.limit = 0U;
  CHECK_FALSE(RequestCheck::check(find).has_value());
  find.limit = 1U;
  find.where.tag = TextMatch{"(", false};
  const auto wrong = RequestCheck::check(find);
  REQUIRE_FALSE(wrong.has_value());
  CHECK_FALSE(wrong.error().filterId.has_value());
}
}  // namespace
}  // namespace iv::logcat
