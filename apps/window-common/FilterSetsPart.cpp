#include "FilterSetsPart.h"

#include <array>
#include <format>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/app/AppSettings.h"
#include "iv/logcat/app/filters/FilterRecords.h"
#include "iv/logcat/app/filters/FilterSets.h"

namespace iv::apps {
namespace {

constexpr std::string_view ROWS_KEY = "filters";

// The set of an item, with no IDs.
logcat::NamedFilters setOf(const kvstorage::Item& i_item,
                           const int64_t i_version) {
  logcat::NamedFilters set;
  if (const kvstorage::Scalar* const name = i_item.fields.find("name")) {
    if (const auto* const text = std::get_if<std::string>(name)) {
      set.name = *text;
    }
  }
  if (const kvstorage::Scalar* const on = i_item.fields.find("on")) {
    if (const bool* const flag = std::get_if<bool>(on)) {
      set.on = *flag;
    }
  }
  for (const kvstorage::Record& row : i_item.rows) {
    if (std::optional<logcat::FilterItem> item =
            logcat::FilterRecords::itemOf(row, i_version)) {
      set.items.push_back(std::move(*item));
    }
  }
  return set;
}

// The item of a set, without its place among the sets.
kvstorage::Item itemOf(const logcat::NamedFilters& i_set) {
  kvstorage::Item item{
      .fields = kvstorage::Record{std::vector<kvstorage::Field>{
          {"name", i_set.name}, {"on", i_set.on}}},
      .rowsKey = std::string(ROWS_KEY),
      .rows = {}};
  for (const logcat::FilterItem& filter : i_set.items) {
    item.rows.push_back(logcat::FilterRecords::recordOf(filter));
  }
  return item;
}

std::vector<logcat::NamedFilters> setsOf(
    const std::vector<kvstorage::Item>& i_items) {
  std::vector<logcat::NamedFilters> sets;
  sets.reserve(i_items.size());
  for (const kvstorage::Item& item : i_items) {
    sets.push_back(setOf(item, logcat::AppSettings::FILTERS_VERSION));
  }
  return sets;
}

// What a filter does: its patterns, its levels and its color.
config::RowText describe(const kvstorage::Record& i_row) {
  config::RowText text;
  for (const auto& [key, value] : i_row.fields()) {
    const auto* const string = std::get_if<std::string>(&value);
    if (key == "kind") {
      if (string != nullptr && *string == "positive") {
        text.mark = "+";
      } else if (string != nullptr && *string == "negative") {
        text.mark = "−";
      }
      continue;
    }
    std::string part;
    if (string != nullptr && key != "name") {
      part = std::format("{}: {}", key, *string);
    } else if (key == "enabled") {
      part = "unchecked";
    } else {
      continue;
    }
    text.detail += (text.detail.empty() ? "" : "   ") + part;
  }
  return text;
}

}  // namespace

config::ListPart FilterSetsPart::make(
    const std::function<const logcat::AppState&()>& i_read,
    const std::function<void(logcat::AppMsg)>& i_send) {
  return {
      .id = std::string(ID),
      .title = "Filter sets",
      .note = "All sets",
      .rowsKey = std::string(ROWS_KEY),
      .labelKey = "name",
      .switchKey = "on",
      .version = logcat::AppSettings::FILTERS_VERSION,
      .rowsRenamed = true,
      .uniqueNames = true,
      .mayBeEmpty = false,
      .items =
          [i_read] {
            std::vector<kvstorage::Item> items;
            for (const logcat::NamedFilters& set : i_read().filters.sets) {
              items.push_back(itemOf(set));
            }
            return items;
          },
      .clean =
          [](const kvstorage::Item& i_item, const int64_t i_version) {
            return itemOf(setOf(i_item, i_version));
          },
      .describe = describe,
      .room =
          [i_read] {
            const size_t held =
                logcat::FilterSets::count(i_read().filters.sets);
            return held < logcat::FilterSets::MOST_FILTERS
                       ? logcat::FilterSets::MOST_FILTERS - held
                       : 0U;
          },
      .add =
          [i_send](const std::vector<kvstorage::Item>& i_items) {
            i_send(logcat::ToFilters{logcat::SetsImported{setsOf(i_items)}});
          },
      .put =
          [i_send](const std::vector<kvstorage::Item>& i_items,
                   const bool i_replaceAll) {
            i_send(logcat::ToFilters{
                logcat::SetsPut{setsOf(i_items), i_replaceAll}});
          }};
}

std::optional<size_t> FilterSetsPart::indexOf(
    const logcat::FiltersState& i_state, const logcat::SetId i_set) {
  for (size_t at = 0U; at < i_state.sets.size(); ++at) {
    if (i_state.sets[at].id == i_set) {
      return at;
    }
  }
  return std::nullopt;
}

}  // namespace iv::apps
