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
  // Said over this row, which is the first of a group.
  std::string_view heading = {};
  // Dimmed, at the right.
  std::string_view detail = {};
  // The byte offsets of the characters to mark, from the smallest.
  std::span<const size_t> marks = {};
  // A guess: the value misses some characters of what the user typed. It has
  // the chip "Did you mean".
  bool guess = false;
  // Under the row before it, so further to the right.
  bool indent = false;
};

struct SuggestionsSpec {
  const char* id = "suggestions";
  std::span<const SuggestionRow> rows = {};
  // The row that the keys chose, if one.
  std::optional<size_t> selected = {};
  // The keys have just moved the choice, so its row scrolls into view.
  bool reveal = false;
  // Said in place of the rows, when there are none and no note.
  std::string_view empty = {};
  // Said under the rows. It does not scroll with them.
  std::string_view note = {};
};

struct SuggestionsResult {
  // The row that was clicked.
  std::optional<size_t> picked;
  // The mouse went down in this frame on the drop-down: a row, a heading, the
  // note or the scrollbar, but not the words for no rows. Dear ImGui takes the
  // keyboard from a text field at each press, so the field must not take that
  // for leaving it.
  bool pressed = false;
};

// The list of values under a text field. It is as high as its rows, up to
// MAX_LINES of them, and then it scrolls. It sits under the last item
// drawn, as wide as its widest row, from 240 to 480 logical units, and it moves
// to the left to stay inside the window. It never takes the keyboard when it
// appears. Call it every frame in which it is open, right after the field.
class Suggestions {
 public:
  static constexpr float LINE_HEIGHT = 22.0F;
  static constexpr float MAX_LINES = 18.0F;

  static SuggestionsResult draw(const SuggestionsSpec& i_spec,
                                const Look& i_look);

  // The width of the list for a field of this width and these rows: that of the
  // widest row, at least the field, from 240 to 480. Needs a Dear ImGui
  // context.
  static float widthFor(const SuggestionsSpec& i_spec, float i_fieldWidth,
                        const Look& i_look);
};

}  // namespace iv::ui
