#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "iv/logcat/app/RecentList.h"
#include "iv/logcat/ui/FieldSuggester.h"
#include "iv/ui/Look.h"
#include "iv/ui/TextField.h"

namespace iv::logcat {

// The fields that have a drop-down: the four of the quick filter, by
// QuickField, then the search. The four of the filter dialog are the first
// four too, with a SuggestMemory of their own.
enum SuggestField : uint8_t {
  SUGGEST_FIELD_PID = 0,
  SUGGEST_FIELD_TID,
  SUGGEST_FIELD_TAG,
  SUGGEST_FIELD_MESSAGE,
  SUGGEST_FIELD_SEARCH,
  SUGGEST_FIELD_MAX,
};

// The field that the user is in, and its cursor.
struct SuggestPlace {
  SuggestField field = SUGGEST_FIELD_PID;
  size_t cursor = 0U;
};

// What the drop-downs remember between frames. There is one open at a time, so
// the quick filter and the search field share this one value.
struct SuggestMemory {
  // The field whose drop-down is open. It opens when its field gets the
  // keyboard or is typed in, and closes when the user leaves the field, or
  // picks a value.
  std::optional<SuggestField> open;
  // The row of the open drop-down that the keys chose, counted through all
  // the groups. None at first, so that Enter keeps the text.
  std::optional<size_t> selected;
  // What that row said when it was chosen. When the rows change and it says
  // something else, nothing is chosen any more.
  std::string selectedText;
  // Whether the field of the open drop-down has the keyboard. A press of the
  // mouse on the drop-down takes it from the field, and the drop-down stays.
  bool keyboard = false;
  // The field that has the keyboard, or that gets it back.
  std::optional<SuggestPlace> place;
  // The field must take the keyboard back in the next frame.
  bool regains = false;
  // The frames in which the field may still get the keyboard that it was given
  // back. The drop-down does not open for that. More than 0 while it waits.
  uint8_t returning = 0U;
};

// What a field must take before it is drawn.
struct FieldReturn {
  FieldEdit edit;
  // The text is what a pick made. If not, the field only gets the keyboard
  // back, with the text it has.
  bool isPick = false;
};

struct FieldDropSpec {
  SuggestField field = SUGGEST_FIELD_PID;
  // The text of the field, after what was typed in this frame.
  std::string_view text = {};
  // Null: the field shows no recent values.
  const RecentValues* recent = nullptr;
  // Null: only the recent values show.
  FieldSuggester* suggester = nullptr;
  // The text was made by a pick in this frame.
  bool isPicked = false;
};

// What the drop-down of a field asks of the bar, after one frame.
struct DropOutcome {
  // A recent value was chosen: Enter on a selected row, or a click on a row.
  std::optional<std::string> picked;
  // Enter was pressed in the field, but not on a row of the suggester.
  bool entered = false;
  // The user left the field: Enter, Escape, the Tab key, or a click outside.
  bool left = false;
};

// The drop-down under a text field: its recent values, then the rows of the
// suggester. For each field, call before(), draw the field with what it gives,
// then call draw(). At the end of a view with no field that is
// seen, tell the suggester so.
class FieldDropDown {
 public:
  // What the field must take in this frame, if anything. i_text is the text
  // that it has.
  static std::optional<FieldReturn> before(SuggestField i_field,
                                           std::string_view i_text,
                                           FieldSuggester* i_suggester,
                                           SuggestMemory& o_memory);

  // The same, as the field takes it. Valid as long as i_back.
  static std::optional<ui::TextFieldEdit> editOf(
      const std::optional<FieldReturn>& i_back);

  // Called right after the field is drawn. It opens while the field has the
  // keyboard, and keeps the choice of the keys.
  static DropOutcome draw(const FieldDropSpec& i_spec,
                          const ui::TextFieldResult& i_typed,
                          const ui::Look& i_look, SuggestMemory& o_memory);

  // Whether the user is in a field that a suggester sees.
  static bool isSeen(const SuggestMemory& i_memory);
  // Whether a field waits to get the keyboard back, so that the window must
  // draw again at once.
  static bool isReturning(const SuggestMemory& i_memory);
};

}  // namespace iv::logcat
