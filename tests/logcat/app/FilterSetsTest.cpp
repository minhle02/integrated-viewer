#include <catch2/catch_test_macros.hpp>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/app/filters/FilterSets.h"
#include "iv/logcat/app/filters/FiltersUpdate.h"
#include "iv/mvu/Compose.h"
#include "support/Required.h"

namespace iv::logcat {
namespace {

std::vector<FiltersOut> apply(FiltersState& o_state, const FiltersMsg& i_msg) {
  return mvu::Compose::child<FiltersUpdate>(o_state, i_msg);
}

FilterItem onTag(const std::string& i_tag) {
  FilterItem item;
  item.filter.kind = FILTER_KIND_NEGATIVE;
  item.filter.when.tag = TextMatch{i_tag, false};
  return item;
}

NamedFilters setNamed(const std::string& i_name, const bool i_on,
                      const std::vector<std::string>& i_tags) {
  NamedFilters set{
      .id = 0U, .name = i_name, .on = i_on, .order = 0, .items = {}};
  for (const std::string& tag : i_tags) {
    set.items.push_back(onTag(tag));
  }
  return set;
}

std::optional<SetsChanged> changed(const std::vector<FiltersOut>& i_out) {
  for (const FiltersOut& out : i_out) {
    if (const auto* const sets = std::get_if<SetsChanged>(&out)) {
      return *sets;
    }
  }
  return std::nullopt;
}

bool submits(const std::vector<FiltersOut>& i_out) {
  for (const FiltersOut& out : i_out) {
    if (std::holds_alternative<FiltersSubmitted>(out)) {
      return true;
    }
  }
  return false;
}

std::vector<std::string> names(const FiltersState& i_state) {
  return FilterSets::names(i_state.sets);
}

// "My filters" with a filter on A, and the set Car with one on B.
FiltersState two() {
  FiltersState state;
  apply(state, FilterAdded{onTag("A")});
  apply(state, SetAdded{"Car"});
  apply(state, FilterAdded{onTag("B"), state.sets.back().id});
  return state;
}

TEST_CASE("Sets: a new set is on, and gets a free name and ID") {
  FiltersState state;
  state.nextSetId = 1U;
  apply(state, SetAdded{""});
  apply(state, SetAdded{""});
  apply(state, SetAdded{"my filters"});
  CHECK(names(state) == std::vector<std::string>{"My filters", "New set",
                                                 "New set (2)",
                                                 "my filters (2)"});
  CHECK(state.sets[1].id == 2U);
  CHECK(state.sets[3].id == 4U);
  CHECK(state.sets[3].order == 4);
}

TEST_CASE("Sets: a switch changes the list that the log uses, not the boxes") {
  FiltersState state = two();
  const SetId car = state.sets[1].id;
  const auto out = apply(state, SetToggled{car, false});
  CHECK(testsupport::Required::of(changed(out)).changed ==
        std::vector<SetId>{car});
  CHECK_FALSE(submits(out));  // it waits for Apply
  CHECK(state.active[0].filter.enabled);
  CHECK_FALSE(state.active[1].filter.enabled);
  CHECK(state.sets[1].items[0].filter.enabled);
  apply(state, SetsAllToggled{false});
  CHECK_FALSE(state.active[0].filter.enabled);
}

TEST_CASE("Sets: a filter moves to another set, at its end") {
  FiltersState state = two();
  const FilterItem a = state.sets[0].items[0];
  const auto out = apply(state, FilterChanged{a, state.sets[1].id});
  CHECK(testsupport::Required::of(changed(out)).changed.size() == 2U);
  CHECK(state.sets[0].items.empty());
  REQUIRE(state.sets[1].items.size() == 2U);
  CHECK(state.sets[1].items[1].filter.id == a.filter.id);
  // A move stays inside its set.
  apply(state, FilterMoved{a.filter.id, FILTER_STEP_DOWN});
  CHECK(state.sets[1].items[1].filter.id == a.filter.id);
}

TEST_CASE("Sets: a move exchanges the orders, and the last set stays") {
  FiltersState state = two();
  const SetId car = state.sets[1].id;
  apply(state, SetMoved{car, FILTER_STEP_UP});
  CHECK(names(state) == std::vector<std::string>{"Car", "My filters"});
  CHECK(state.sets[0].order == 1);
  CHECK(state.sets[1].order == 2);
  apply(state, SetOpened{car, false});
  const auto out = apply(state, SetRemoved{car});
  CHECK(testsupport::Required::of(changed(out)).removed ==
        std::vector<SetId>{car});
  CHECK(state.closed.empty());
  apply(state, SetRemoved{1U});
  CHECK(state.sets.size() == 1U);
}

TEST_CASE("Sets: a rename takes no name of another set") {
  FiltersState state = two();
  const SetId car = state.sets[1].id;
  apply(state, SetRenamed{car, "MY FILTERS"});
  CHECK(state.sets[1].name == "MY FILTERS (2)");
  apply(state, SetRenamed{car, "  "});
  CHECK(state.sets[1].name == "MY FILTERS (2)");
  apply(state, SetRenamed{car, "my filters (2)"});
  CHECK(state.sets[1].name == "my filters (2)");
}

TEST_CASE("Sets: all sets hold 500 filters at most") {
  FiltersState state;
  for (size_t at = 0U; at < FilterSets::MOST_FILTERS + 3U; ++at) {
    apply(state, FilterAdded{onTag("x")});
  }
  CHECK(FilterSets::count(state.sets) == FilterSets::MOST_FILTERS);
  apply(state, SetsImported{{setNamed("More", true, {"y"})}});
  CHECK(state.sets.size() == 1U);
}

TEST_CASE("Sets: imported sets are added with new IDs, and on ones apply") {
  FiltersState state = two();
  auto out = apply(state, SetsImported{{setNamed("Car", false, {"C"})}});
  CHECK_FALSE(submits(out));
  CHECK(state.sets[2].name == "Car (2)");
  CHECK(state.sets[2].items[0].filter.id == 3U);
  CHECK(state.sets[2].order == 3);
  out = apply(state, SetsImported{{setNamed("Hunt", true, {"D"})}});
  CHECK(submits(out));
}

TEST_CASE("Sets: a put of the same sets changes nothing") {
  FiltersState state = two();
  apply(state, FiltersApplyPressed{});
  apply(state, FiltersReplied{});
  const std::vector<NamedFilters> before = state.sets;
  const auto out = apply(state, SetsPut{{setNamed("CAR", true, {"B"})}, false});
  // The name differs in case only, so the set changes, and its filter too.
  CHECK(changed(out).has_value());
  state.sets = before;
  const auto again = apply(state, SetsPut{{setNamed("My filters", true, {"A"}),
                                           setNamed("Car", true, {"B"})},
                                          true});
  CHECK_FALSE(changed(again).has_value());
  CHECK_FALSE(submits(again));
  CHECK(state.sets == before);
}

TEST_CASE("Sets: a put replaces by name, and the set keeps its ID and place") {
  FiltersState state = two();
  const SetId car = state.sets[1].id;
  const auto out = apply(
      state, SetsPut{{setNamed("Car", true, {"Z"}), setNamed("New", true, {})},
                     false});
  CHECK(submits(out));
  CHECK(names(state) == std::vector<std::string>{"My filters", "Car", "New"});
  CHECK(state.sets[1].id == car);
  CHECK(testsupport::Required::of(state.sets[1].items[0].filter.when.tag)
            .pattern == "Z");
  CHECK(state.sets[2].order == 3);
}

TEST_CASE("Sets: a put with replaceAll removes the others and orders") {
  FiltersState state = two();
  const SetId car = state.sets[1].id;
  const auto out = apply(
      state, SetsPut{{setNamed("Car", true, {"B"}), setNamed("New", false, {})},
                     true});
  CHECK(testsupport::Required::of(changed(out)).removed ==
        std::vector<SetId>{1U});
  CHECK(names(state) == std::vector<std::string>{"Car", "New"});
  CHECK(state.sets[0].id == car);
  CHECK(state.sets[0].order < state.sets[1].order);
  // Nothing left is not allowed.
  apply(state, SetsPut{{}, true});
  CHECK(state.sets.size() == 2U);
}

}  // namespace
}  // namespace iv::logcat
