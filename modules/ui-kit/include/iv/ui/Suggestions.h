#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

// One row of the drop-down.
struct SuggestionRow {
  std::string_view text;
  // The byte offsets of the characters to mark, from the smallest.
  std::span<const size_t> marks = {};
  // A guess: the value misses some characters of what the user typed. It has
  // the chip "Did you mean".
  bool guess = false;
};

struct SuggestionsSpec {
  const char* id = "suggestions";
  std::span<const SuggestionRow> rows = {};
  // The row that the keys chose, if one.
  std::optional<size_t> selected = {};
  // Said in place of the rows, when there are none.
  std::string_view empty = {};
};

struct SuggestionsResult {
  // The row that was clicked.
  std::optional<size_t> picked;
  // The mouse went down on a row in this frame. Dear ImGui takes the keyboard
  // from a text field at each press, so the field must not take that for
  // leaving it.
  bool pressed = false;
};

// The list of recent values under a text field. It sits under the last item
// drawn, as wide as its widest row, from 240 to 480 logical units, and it moves
// to the left to stay inside the window. It never takes the keyboard when it
// appears. Call it every frame in which it is open, right after the field.
class Suggestions {
 public:
  static SuggestionsResult draw(const SuggestionsSpec& i_spec,
                                const Look& i_look);

  // The width of the list for a field of this width and these rows: that of the
  // widest row, at least the field, from 240 to 480. Needs a Dear ImGui
  // context.
  static float widthFor(const SuggestionsSpec& i_spec, float i_fieldWidth,
                        const Look& i_look);
};

}  // namespace iv::ui
