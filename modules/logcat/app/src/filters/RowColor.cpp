#include "iv/logcat/app/filters/RowColor.h"

#include <algorithm>

namespace iv::logcat {

namespace {

std::optional<ui::UserLook> lookOf(const FilterItem& i_item) {
  if (!i_item.color) {
    return std::nullopt;
  }
  return ui::UserLook{*i_item.color, i_item.style};
}

}  // namespace

std::optional<ui::UserLook> RowColor::of(
    const std::vector<FilterItem>& i_items,
    const std::span<const FilterId> i_matching) {
  const auto matches = [i_matching](const FilterItem& i_item) {
    return std::ranges::contains(i_matching, i_item.filter.id);
  };
  for (const FilterItem& item : i_items) {
    // Switched off, it colors nothing at once, though the engine still says it
    // matches.
    if (item.filter.kind == FILTER_KIND_COLOR && item.filter.enabled &&
        item.color && matches(item)) {
      return lookOf(item);
    }
  }
  const auto positive =
      std::ranges::find_if(i_items, [&matches](const FilterItem& i_item) {
        return i_item.filter.kind == FILTER_KIND_POSITIVE && matches(i_item);
      });
  return positive == i_items.end() ? std::nullopt : lookOf(*positive);
}

}  // namespace iv::logcat
