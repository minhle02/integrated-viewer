#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <string>
#include <vector>

#include "iv/logcat/app/rows/RowMarks.h"

namespace iv::logcat {
namespace {

using Marks = std::vector<std::vector<FilterId>>;

Filter on(const FilterId i_id, const FilterKind i_kind,
          const std::string& i_tag, const bool i_enabled = true) {
  Filter filter;
  filter.id = i_id;
  filter.kind = i_kind;
  filter.enabled = i_enabled;
  filter.when.tag = TextMatch{i_tag, false};
  return filter;
}

FilterItem item(const Filter& i_filter) {
  FilterItem made;
  made.filter = i_filter;
  return made;
}

// A row whose line is at level I, on this tag.
Row rowOn(const std::string& i_tag) {
  Row row;
  row.line = "11-29 09:21:04.103  1  2 I " + i_tag + ": up";
  return row;
}

MarkRules rulesOf(const std::vector<Filter>& i_filters) {
  return MarkRules{i_filters};
}

FiltersState state() {
  FiltersState filters;
  filters.active = {item(on(1U, FILTER_KIND_POSITIVE, "A")),
                    item(on(2U, FILTER_KIND_COLOR, "B")),
                    item(on(3U, FILTER_KIND_NEGATIVE, "C")),
                    item(on(4U, FILTER_KIND_COLOR, "D", false)),
                    item(on(5U, FILTER_KIND_COLOR, "E"))};
  filters.applied.filters = {on(6U, FILTER_KIND_NEGATIVE, "F"),
                             on(7U, FILTER_KIND_POSITIVE, "G"),
                             on(8U, FILTER_KIND_POSITIVE, "H", false),
                             on(9U, FILTER_KIND_POSITIVE, "I")};
  return filters;
}

std::vector<FilterId> ids(const MarkRules& i_rules) {
  std::vector<FilterId> found;
  found.reserve(i_rules.filters.size());
  for (const Filter& filter : i_rules.filters) {
    found.push_back(filter.id);
  }
  return found;
}

TEST_CASE(
    "Rules are the colors of the list, then the positives of the engine") {
  const MarkRules rules = RowMarks::rulesOf(state());

  // Not the positive filters of the list, which the engine may not have yet.
  REQUIRE(ids(rules) == std::vector<FilterId>{2U, 5U, 7U, 9U});
}

TEST_CASE("Without filters there are no rules") {
  REQUIRE(RowMarks::rulesOf(FiltersState{}).filters.empty());
}

TEST_CASE("Rules are the same when their filters are, in order") {
  const MarkRules rules = RowMarks::rulesOf(state());
  REQUIRE(RowMarks::same(rules, RowMarks::rulesOf(state())));

  FiltersState edited = state();
  edited.active[1].filter.when.tag = TextMatch{"B", true};
  REQUIRE_FALSE(RowMarks::same(rules, RowMarks::rulesOf(edited)));

  FiltersState moved = state();
  std::swap(moved.active[1], moved.active[4]);
  REQUIRE_FALSE(RowMarks::same(rules, RowMarks::rulesOf(moved)));

  FiltersState removed = state();
  removed.active.erase(removed.active.begin() + 1);
  REQUIRE_FALSE(RowMarks::same(rules, RowMarks::rulesOf(removed)));
  REQUIRE_FALSE(RowMarks::same(rules, MarkRules{}));
}

TEST_CASE("What does not mark leaves the rules as they were") {
  const MarkRules rules = RowMarks::rulesOf(state());
  FiltersState other = state();
  // The positive and negative filters of the list, and a color one that is off.
  other.active[0].filter.when.tag = TextMatch{"Z", false};
  other.active[2].filter.enabled = false;
  other.active[3].filter.when.tag = TextMatch{"Z", false};
  // A color filter's name and color do not change which rows it matches.
  other.active[1].name = "renamed";
  other.active[1].color = ui::UserColor{ui::USER_HUE_PURPLE};
  // Moving the filters that do not mark does not change their order.
  std::swap(other.active[0], other.active[2]);

  REQUIRE(RowMarks::same(rules, RowMarks::rulesOf(other)));
}

TEST_CASE("Rows are marked by every rule that matches them, in order") {
  const MarkRules rules = rulesOf({on(4U, FILTER_KIND_COLOR, "Net"),
                                   on(2U, FILTER_KIND_POSITIVE, "N"),
                                   on(9U, FILTER_KIND_COLOR, "Gps")});
  const std::vector<Row> rows{rowOn("Net"), rowOn("Gps"), rowOn("Audio")};

  const Marks marks = RowMarks::of(rules, rows);

  REQUIRE(marks.size() == 3U);
  CHECK(marks[0] == std::vector<FilterId>{4U, 2U});
  CHECK(marks[1] == std::vector<FilterId>{9U});
  CHECK(marks[2].empty());
}

TEST_CASE("A row that does not parse has no marks") {
  const MarkRules rules = rulesOf({on(1U, FILTER_KIND_COLOR, "Net")});
  Row damaged;
  damaged.line = "--------- beginning of main";
  const std::vector<Row> rows{rowOn("Net"), damaged, Row{}};

  const Marks marks = RowMarks::of(rules, rows);

  REQUIRE(marks.size() == 3U);
  CHECK(marks[0] == std::vector<FilterId>{1U});
  CHECK(marks[1].empty());
  CHECK(marks[2].empty());
}

TEST_CASE("With no rules, or no rows, there is nothing to mark") {
  const std::vector<Row> rows{rowOn("Net"), rowOn("Gps")};

  const Marks none = RowMarks::of(MarkRules{}, rows);

  REQUIRE(none.size() == 2U);
  CHECK(none[0].empty());
  CHECK(none[1].empty());
  CHECK(RowMarks::of(rulesOf({on(1U, FILTER_KIND_COLOR, "Net")}), {}).empty());
}

TEST_CASE("A filter that does not compile marks nothing, and the rest do") {
  const MarkRules rules =
      rulesOf({on(1U, FILTER_KIND_COLOR, "("), on(2U, FILTER_KIND_COLOR, "Net"),
               on(3U, FILTER_KIND_COLOR, "[")});
  const std::vector<Row> rows{rowOn("Net"), rowOn("Gps")};

  const Marks marks = RowMarks::of(rules, rows);

  REQUIRE(marks.size() == 2U);
  CHECK(marks[0] == std::vector<FilterId>{2U});
  CHECK(marks[1].empty());
}

TEST_CASE("A line that is not logcat is marked by its message alone") {
  Row marker;
  marker.line = "--------- beginning of crash";
  Filter crash;
  crash.id = 1U;
  crash.kind = FILTER_KIND_COLOR;
  crash.when.message = TextMatch{"crash", false};
  const MarkRules rules = rulesOf({crash, on(2U, FILTER_KIND_COLOR, ".")});

  const Marks marks = RowMarks::of(rules, std::vector<Row>{marker});

  // The tag filter matches any tag, but this line has none.
  REQUIRE(marks.size() == 1U);
  CHECK(marks[0] == std::vector<FilterId>{1U});
}

}  // namespace
}  // namespace iv::logcat
