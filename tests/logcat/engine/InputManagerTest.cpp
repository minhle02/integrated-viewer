#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "FunctionHandler.h"
#include "InputManager.h"

namespace iv::logcat {
namespace {

// Everything waiting in a looper.
std::vector<Request> waitingIn(Looper& o_looper) {
  std::vector<Request> requests;
  FunctionHandler handler(
      [&](const Request& i_request) { requests.push_back(i_request); });
  while (o_looper.loopOnce(handler)) {
  }
  return requests;
}

TEST_CASE("InputManager posts valid requests in order") {
  Looper looper;
  InputManager input(looper);

  CHECK(input.post(OpenFiles{{"a.log", "b.log"}}).has_value());
  CHECK(input.post(FetchRows{uint64_t{7}, 10U}).has_value());
  CHECK(input.post(FetchRows{LineId{1U, 2U}, 10U}).has_value());
  CHECK(input.post(CloseSession{}).has_value());
  CHECK(input.post(FetchRows{uint64_t{0}, 10000U}).has_value());

  const std::vector<Request> requests = waitingIn(looper);
  REQUIRE(requests.size() == 5U);
  CHECK(std::holds_alternative<OpenFiles>(requests[0]));
  CHECK(std::get<OpenFiles>(requests[0]).paths.size() == 2U);
  CHECK(std::get<uint64_t>(std::get<FetchRows>(requests[1]).start) == 7U);
  const LineId line = std::get<LineId>(std::get<FetchRows>(requests[2]).start);
  CHECK(line.segment == 1U);
  CHECK(line.line == 2U);
  CHECK(std::holds_alternative<CloseSession>(requests[3]));
}

TEST_CASE("InputManager rejects a request that cannot be right") {
  Looper looper;
  InputManager input(looper);

  const auto noFiles = input.post(OpenFiles{});
  const auto noRows = input.post(FetchRows{uint64_t{0}, 0U});
  const auto tooMany = input.post(FetchRows{uint64_t{0}, 10001U});

  REQUIRE_FALSE(noFiles.has_value());
  CHECK(noFiles.error().error.code == base::ERROR_CODE_INVALID_ARGUMENT);
  REQUIRE_FALSE(noRows.has_value());
  CHECK(noRows.error().error.code == base::ERROR_CODE_INVALID_ARGUMENT);
  REQUIRE_FALSE(tooMany.has_value());
  CHECK(tooMany.error().error.code == base::ERROR_CODE_INVALID_ARGUMENT);
  CHECK(waitingIn(looper).empty());
}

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

TEST_CASE("InputManager posts a layer that is right") {
  Looper looper;
  InputManager input(looper);
  Filter blankButOff{2U, FILTER_KIND_POSITIVE, false, {}};

  CHECK(input.post(SetLayer{LAYER_FILTERS, {}, LAYER_EXTENT_ALL})
            .has_value());  // no filters at all
  CHECK(input
            .post(SetLayer{LAYER_FILTERS,
                           {filterOn(1U, "a"), blankButOff},
                           LAYER_EXTENT_ALL})
            .has_value());
  CHECK(input.post(SetLayer{LAYER_QUICK, {filterOn(0U, "a")}, LAYER_EXTENT_ALL})
            .has_value());
  CHECK(input
            .post(SetLayer{LAYER_SEARCH, searchFor("a|b", true),
                           LAYER_EXTENT_SHOWN})
            .has_value());

  CHECK(waitingIn(looper).size() == 4U);
}

TEST_CASE("InputManager checks a search and the fetch of its results") {
  Looper looper;
  InputManager input(looper);

  const auto empty =
      input.post(SetLayer{LAYER_SEARCH, searchFor(""), LAYER_EXTENT_SHOWN});
  const auto invalid =
      input.post(SetLayer{LAYER_SEARCH, searchFor("("), LAYER_EXTENT_SHOWN});
  const auto noRows = input.post(FetchRows{uint64_t{0}, 0U, 0U, PANEL_SEARCH});
  const auto tooMany =
      input.post(FetchRows{uint64_t{0}, 10001U, 0U, PANEL_SEARCH});

  for (const auto* const rejected : {&empty, &invalid, &noRows, &tooMany}) {
    REQUIRE_FALSE(rejected->has_value());
    CHECK(rejected->error().error.code == base::ERROR_CODE_INVALID_ARGUMENT);
  }
  // The search is not a filter of the list: none is named.
  CHECK_FALSE(invalid.error().filterId.has_value());
  CHECK(waitingIn(looper).empty());

  CHECK(
      input.post(FetchRows{uint64_t{0}, 10000U, 0U, PANEL_SEARCH}).has_value());
  CHECK(input.post(SetLayer{LAYER_SEARCH, {}, LAYER_EXTENT_ALL}).has_value());
  CHECK(waitingIn(looper).size() == 2U);
}

TEST_CASE("InputManager rejects a layer or a panel there is not") {
  Looper looper;
  InputManager input(looper);

  const auto layer = input.post(SetLayer{LAYER_MAX, {}, LAYER_EXTENT_ALL});
  const auto extent = input.post(
      SetLayer{LAYER_QUICK, {}, static_cast<LayerExtent>(LAYER_EXTENT_MAX)});
  const auto rows =
      input.post(FetchRows{uint64_t{0}, 1U, 0U, static_cast<Panel>(PANEL_MAX)});
  const auto copy =
      input.post(FetchCopy{static_cast<Panel>(PANEL_MAX), {{0U, 1U}}, 1U});

  for (const auto* const rejected : {&layer, &extent}) {
    REQUIRE_FALSE(rejected->has_value());
    CHECK(rejected->error().error.code == base::ERROR_CODE_INVALID_ARGUMENT);
  }
  REQUIRE_FALSE(rows.has_value());
  REQUIRE_FALSE(copy.has_value());
  CHECK(waitingIn(looper).empty());
}

TEST_CASE("InputManager checks the rows of a copy") {
  Looper looper;
  InputManager input(looper);
  const auto copy = [&input](std::vector<RowSpan> i_spans) {
    return input.post(FetchCopy{PANEL_LOG, std::move(i_spans), 1U}).has_value();
  };
  CHECK(copy({{0U, 10000U}}));
  CHECK(copy({{0U, 5U}, {5U, 1U}, {90U, 4000U}}));
  CHECK_FALSE(copy({}));
  CHECK_FALSE(copy({{3U, 0U}}));
  CHECK_FALSE(copy({{0U, 5U}, {4U, 1U}}));           // one over another
  CHECK_FALSE(copy({{9U, 1U}, {2U, 1U}}));           // out of order
  CHECK_FALSE(copy({{0U, 6000U}, {9000U, 4001U}}));  // too many
}

TEST_CASE("InputManager counts a pid or tid pattern as a condition") {
  Looper looper;
  InputManager input(looper);
  Predicate pid;
  pid.pid = TextMatch{"12", false};
  Predicate tid;
  tid.tid = TextMatch{"12", false};
  Predicate bad;
  bad.tid = TextMatch{"(", false};

  CHECK(input
            .post(SetLayer{LAYER_FILTERS,
                           {Filter{1U, FILTER_KIND_NEGATIVE, true, pid},
                            Filter{2U, FILTER_KIND_NEGATIVE, true, tid}},
                           LAYER_EXTENT_ALL})
            .has_value());
  const auto rejected =
      input.post(SetLayer{LAYER_FILTERS,
                          {Filter{3U, FILTER_KIND_NEGATIVE, true, bad}},
                          LAYER_EXTENT_ALL});

  REQUIRE_FALSE(rejected.has_value());
  CHECK(rejected.error().filterId == std::optional<FilterId>(3U));
  CHECK(waitingIn(looper).size() == 1U);
}

TEST_CASE("InputManager rejects a layer with a color filter, on or off") {
  Looper looper;
  InputManager input(looper);
  Filter color = filterOn(5U, "a");
  color.kind = FILTER_KIND_COLOR;
  Filter off = color;
  off.id = 6U;
  off.enabled = false;

  const auto on = input.post(
      SetLayer{LAYER_FILTERS, {filterOn(1U, "a"), color}, LAYER_EXTENT_ALL});
  const auto disabled =
      input.post(SetLayer{LAYER_FILTERS, {off}, LAYER_EXTENT_ALL});

  REQUIRE_FALSE(on.has_value());
  CHECK(on.error().filterId == std::optional<FilterId>(5U));
  CHECK(on.error().error.code == base::ERROR_CODE_INVALID_ARGUMENT);
  REQUIRE_FALSE(disabled.has_value());
  CHECK(disabled.error().filterId == std::optional<FilterId>(6U));
  CHECK(waitingIn(looper).empty());
}

TEST_CASE("InputManager rejects a wrong layer and names the filter") {
  Looper looper;
  InputManager input(looper);
  const Filter blank{4U, FILTER_KIND_NEGATIVE, true, {}};
  Predicate badQuick;
  badQuick.tag = TextMatch{"(", false};

  const auto noCondition = input.post(
      SetLayer{LAYER_FILTERS, {filterOn(1U, "a"), blank}, LAYER_EXTENT_ALL});
  const auto badPattern = input.post(SetLayer{
      LAYER_FILTERS, {filterOn(1U, "a"), filterOn(2U, "(")}, LAYER_EXTENT_ALL});
  const auto repeated = input.post(SetLayer{
      LAYER_FILTERS, {filterOn(3U, "a"), filterOn(3U, "b")}, LAYER_EXTENT_ALL});
  const auto quick =
      input.post(SetLayer{LAYER_QUICK,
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
  CHECK(waitingIn(looper).empty());
}

}  // namespace
}  // namespace iv::logcat
