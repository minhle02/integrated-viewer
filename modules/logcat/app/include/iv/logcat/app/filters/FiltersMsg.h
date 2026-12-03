#pragma once

#include <cstdint>
#include <optional>
#include <variant>

#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/core/Filter.h"
#include "iv/logcat/core/LogLine.h"
#include "iv/logcat/core/TextMatch.h"
#include "iv/logcat/engine/RequestError.h"

namespace iv::logcat {

enum FilterStep : uint8_t {
  FILTER_STEP_UP = 0,
  FILTER_STEP_DOWN,
  FILTER_STEP_MAX,
};

// A new filter, at the end of the list. Its ID is given here.
struct FilterAdded {
  FilterItem item;
};
// The filter with this item's ID becomes this item.
struct FilterChanged {
  FilterItem item;
};
struct FilterRemoved {
  FilterId id = 0U;
};
struct FilterMoved {
  FilterId id = 0U;
  FilterStep step = FILTER_STEP_UP;
};
// A filter's checkbox.
struct FilterToggled {
  FilterId id = 0U;
  bool enabled = false;
};
// The checkbox for all of them.
struct FiltersAllToggled {
  bool enabled = false;
};
// The text of the quick filters.
struct QuickEdited {
  std::optional<TextMatch> pid;
  std::optional<TextMatch> tid;
  std::optional<TextMatch> tag;
  std::optional<TextMatch> message;
};
// Apply the quick filter alone: Enter in one of its fields, or a pause in
// typing. Changes waiting in the list of filters keep waiting.
struct QuickApplyPressed {};
// Drop the quick filter, levels and all, at once.
struct QuickCleared {};
// A level button. It applies as it is pressed.
struct LevelToggled {
  LogLevel level = LOG_LEVEL_UNKNOWN;
};
// Apply, or Enter.
struct FiltersApplyPressed {};
// The engine's answer to a set: no error if it took it.
struct FiltersReplied {
  std::optional<RequestError> error;
};

using FiltersMsg =
    std::variant<FilterAdded, FilterChanged, FilterRemoved, FilterMoved,
                 FilterToggled, FiltersAllToggled, QuickEdited,
                 QuickApplyPressed, QuickCleared, LevelToggled,
                 FiltersApplyPressed, FiltersReplied>;

}  // namespace iv::logcat
