#include "iv/logcat/app/rows/RowMarks.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "iv/logcat/app/filters/FilterChanges.h"
#include "iv/logcat/core/FilterMarker.h"
#include "iv/logcat/core/LogLine.h"
#include "iv/logcat/core/LogLineParser.h"

namespace iv::logcat {
namespace {

// A marker of the filters. A filter that does not compile is left out, with the
// rest still marking.
std::optional<FilterMarker> markerOf(std::vector<Filter> i_filters) {
  while (true) {
    auto marker = FilterMarker::create(i_filters);
    if (marker) {
      return std::move(*marker);
    }
    const std::optional<FilterId> bad = marker.error().filterId;
    const size_t before = i_filters.size();
    std::erase_if(i_filters, [&bad](const Filter& i_filter) {
      return i_filter.id == bad;
    });
    if (i_filters.size() == before) {
      return std::nullopt;
    }
  }
}

}  // namespace

MarkRules RowMarks::rulesOf(const FiltersState& i_state) {
  MarkRules rules;
  for (const FilterItem& item : i_state.items) {
    if (item.filter.enabled && item.filter.kind == FILTER_KIND_COLOR) {
      rules.filters.push_back(item.filter);
    }
  }
  for (const Filter& filter : i_state.applied.filters) {
    if (filter.enabled && filter.kind == FILTER_KIND_POSITIVE) {
      rules.filters.push_back(filter);
    }
  }
  return rules;
}

bool RowMarks::same(const MarkRules& i_left, const MarkRules& i_right) {
  return std::ranges::equal(
      i_left.filters, i_right.filters,
      [](const Filter& i_one, const Filter& i_other) {
        return i_one.id == i_other.id && i_one.kind == i_other.kind &&
               i_one.enabled == i_other.enabled &&
               FilterChanges::samePredicate(i_one.when, i_other.when);
      });
}

std::vector<std::vector<FilterId>> RowMarks::of(
    const MarkRules& i_rules, const std::span<const Row> i_rows) {
  std::vector<std::vector<FilterId>> marks(i_rows.size());
  if (i_rules.filters.empty()) {
    return marks;
  }
  std::optional<FilterMarker> marker = markerOf(i_rules.filters);
  if (!marker) {
    return marks;
  }
  for (size_t index = 0U; index < i_rows.size(); ++index) {
    const std::optional<LogLine> parsed =
        LogLineParser::parse(i_rows[index].line);
    if (parsed) {
      marks[index] = marker->matching(*parsed);
    }
  }
  return marks;
}

}  // namespace iv::logcat
