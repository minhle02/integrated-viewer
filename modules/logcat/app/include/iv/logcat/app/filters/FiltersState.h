#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/api/RequestError.h"
#include "iv/logcat/app/RecentList.h"
#include "iv/logcat/app/filters/QuickField.h"
#include "iv/logcat/core/Filter.h"
#include "iv/ui/UserColor.h"

namespace iv::logcat {

// A filter as the user has it.
struct FilterItem {
  Filter filter;     // what the engine is given
  std::string name;  // may be empty
  // The color it gives its lines, and how: in the text, or behind it.
  std::optional<ui::UserColor> color;
  ui::UserColorStyle style = ui::USER_COLOR_STYLE_TEXT;
  bool operator==(const FilterItem&) const = default;
};

// Nothing is being waited for.
struct FiltersEditing {};
// A layer has been sent, and its answer has not come.
struct FiltersApplying {
  // What the engine will have once it takes the layer: the set it had, with
  // that layer's part replaced.
  FilterSet sent;
  Layer layer = LAYER_FILTERS;
};
// The engine refused the last layer. It still has the one before.
struct FiltersRejected {
  RequestError error;
};
using FiltersPhase =
    std::variant<FiltersEditing, FiltersApplying, FiltersRejected>;

struct FiltersState {
  std::vector<FilterItem> items;  // in the user's order
  Predicate quick;                // the quick filters, as entered
  // Whether each quick field matches case. It is kept for an empty field too.
  std::array<bool, QUICK_FIELD_MAX> quickMatchCase = {};
  FilterSet applied;  // what the engine has, as the user sees it
  FiltersPhase phase;
  // A color filter that is on and cannot be used, as its pattern is not
  // right: the first of them. The app colors rows itself, so the engine never
  // sees it to refuse it. The others still color.
  std::optional<RequestError> colorError;
  FilterId lastId = 0U;  // never goes back, so none is reused
  // What the user recently used in each quick field, newest first.
  std::array<RecentValues, QUICK_FIELD_MAX> recent;
  // Whether values are added to them. While false, they stay as they are, and
  // do not show.
  bool keepsRecent = true;
  // The fields that the user left while the quick layer waited for its reply.
  QuickFieldMask committing = 0U;
  // False when the settings of the list come from a newer build: the list is
  // not written then.
  bool keepList = true;
};

}  // namespace iv::logcat
