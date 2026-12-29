#pragma once

#include <cstdint>
#include <optional>
#include <variant>

#include "iv/logcat/api/RequestError.h"
#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/app/filters/QuickField.h"
#include "iv/logcat/core/Filter.h"
#include "iv/logcat/core/LogLine.h"
#include "iv/logcat/core/TextMatch.h"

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
// The case button of a quick field. A field with text applies at once.
struct QuickCaseSet {
  QuickField field = QUICK_FIELD_PID;
  bool matchCase = false;
};
// Apply the quick filter alone: a pause in typing. Changes waiting in the list
// of filters keep waiting.
struct QuickApplyPressed {};
// The user left this quick field: Enter, a click outside, the Tab key, or a
// choice from the drop-down. The quick filter applies at once if the engine
// does not have it as entered. The value of the field goes into its recent list
// when the engine takes it.
struct QuickCommitted {
  QuickField field = QUICK_FIELD_PID;
};
// Drop the quick filter, levels and all, at once.
struct QuickCleared {};
// The whole quick filter, levels and all, as another window had it: it applies
// as soon as it can, and its fields go into their recent lists then.
struct QuickSet {
  Predicate quick;
};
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
                 FilterToggled, FiltersAllToggled, QuickEdited, QuickCaseSet,
                 QuickApplyPressed, QuickCommitted, QuickCleared, QuickSet,
                 LevelToggled, FiltersApplyPressed, FiltersReplied>;

}  // namespace iv::logcat
