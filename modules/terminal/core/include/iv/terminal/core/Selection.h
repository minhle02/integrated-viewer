#pragma once

#include <cstdint>
#include <string>

#include "iv/terminal/core/Emulator.h"

namespace iv::terminal {

// A place in the text. The row counts from the oldest line of the scrollback,
// so that it stays on the same text while the screen scrolls.
struct SelectionPoint {
  int32_t row = 0;
  int32_t col = 0;

  bool operator==(const SelectionPoint&) const = default;
};

// What a drag selects at a time.
enum SelectionUnit : uint8_t {
  SELECTION_UNIT_CHAR = 0,
  SELECTION_UNIT_WORD,
  SELECTION_UNIT_LINE,
  SELECTION_UNIT_MAX,
};

// The text that the user selected, from a start to an end in the rows of the
// emulator.
class Selection {
 public:
  // Starts a selection at i_point. With a word or a line, the word or the line
  // of the point is selected, and a drag takes whole words or lines.
  void start(const Emulator& i_emulator, const SelectionPoint i_point,
             const SelectionUnit i_unit);

  // The drag moved to i_point.
  void extend(const Emulator& i_emulator, const SelectionPoint i_point);

  // Selects all the text there is.
  void selectAll(const Emulator& i_emulator);

  void clear();
  bool empty() const { return !m_active; }

  bool contains(const SelectionPoint i_point) const;

  // The selected text: the rows are joined with a line break, and the spaces at
  // the end of a row are cut.
  std::string text(const Emulator& i_emulator) const;

 private:
  struct Range {
    SelectionPoint first;
    SelectionPoint last;
  };

  // The word or the line that i_point is in, as the unit asks.
  Range unitAt(const Emulator& i_emulator, const SelectionPoint i_point) const;

  bool m_active = false;
  SelectionUnit m_unit = SELECTION_UNIT_CHAR;
  Range m_anchor;
  Range m_range;
};

}  // namespace iv::terminal
