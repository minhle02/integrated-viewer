#pragma once

#include <array>
#include <optional>

#include "iv/logcat/app/filters/FiltersMsg.h"
#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/ui/FieldDropDown.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

// What the quick filter keeps between frames. The drop-downs keep theirs in a
// SuggestMemory, which the caller passes, since the search field shares it.
struct QuickFilterMemory {
  // When a quick field was last typed in, until that has been applied.
  std::optional<double> typedAt;
  // The field that is wider than the others, as the user is in it.
  std::optional<SuggestField> wide;
};

struct QuickFilterInput {
  const FiltersState& filters;
  // The width that the fields, their buttons and the level buttons take
  // together.
  float room = 0.0F;
  // Suggests values for the four fields, or null.
  FieldSuggester* suggester = nullptr;
};

// The quick filter in one row: the PID, TID, Tag and Message fields, each with
// its button for matching case and its drop-down, then the level buttons. The
// PID, TID or Tag field that the user is in takes width from the message. It
// applies the filter when typing has paused for half a second, but not while
// the suggester holds the text.
class QuickFilterBar {
 public:
  // The seconds after which it needs a frame, if it is waiting for typing to
  // pause, or if another field gets wide. Continues at the cursor, on the same
  // line as what is drawn before.
  static std::optional<double> draw(
      const QuickFilterInput& i_input, const ui::Look& i_look,
      QuickFilterMemory& o_memory, SuggestMemory& o_suggest,
      const mvu::Dispatch<FiltersMsg>& i_dispatch);

  // The width under which the fields do not get narrower, with their buttons
  // and the level buttons.
  static float narrowest();

  // The button of a field for matching case. Whether it was clicked.
  static bool caseButton(bool i_on, const ui::Look& i_look);
};

}  // namespace iv::logcat
