#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "iv/logcat/app/RecentList.h"
#include "iv/ui/Look.h"
#include "iv/ui/TextField.h"

namespace iv::logcat {

// The fields that have a drop-down of recent values: the four of the quick
// filter, then the search.
enum SuggestField : uint8_t {
  SUGGEST_FIELD_PID = 0,
  SUGGEST_FIELD_TID,
  SUGGEST_FIELD_TAG,
  SUGGEST_FIELD_MESSAGE,
  SUGGEST_FIELD_SEARCH,
  SUGGEST_FIELD_MAX,
};

// What the drop-downs remember between frames. There is one open at a time, so
// the quick filter and the search field share this one value.
struct SuggestMemory {
  // The field whose drop-down is open. It opens when its field gets the
  // keyboard or is typed in, and closes when the user leaves the field, or
  // picks a value.
  std::optional<SuggestField> open;
  // The row of the open drop-down that the keys chose. None at first, so that
  // Enter keeps the text.
  std::optional<size_t> selected;
  // Whether the field of the open drop-down has the keyboard. A press of the
  // mouse on the drop-down takes it from the field, and the drop-down stays.
  bool keyboard = false;
};

// What the drop-down of a field asks of the bar, after one frame.
struct DropOutcome {
  // A value was chosen: Enter on a selected row, or a click on a row.
  std::optional<std::string> picked;
  // Enter was pressed in the field.
  bool entered = false;
  // The user left the field: Enter, Escape, the Tab key, or a click outside.
  bool left = false;
};

// The drop-down of recent values under a text field.
class RecentDropDown {
 public:
  // Called right after the field is drawn. It opens while the field has the
  // keyboard, and keeps the choice of the keys. i_query is the text that the
  // values are matched with.
  static DropOutcome draw(SuggestField i_field,
                          const ui::TextFieldResult& i_typed,
                          std::string_view i_query,
                          const RecentValues& i_recent, const ui::Look& i_look,
                          SuggestMemory& o_memory);
};

}  // namespace iv::logcat
