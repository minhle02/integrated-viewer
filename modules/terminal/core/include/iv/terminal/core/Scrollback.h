#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "iv/terminal/core/Cell.h"

namespace iv::terminal {

// A part of a line where the style does not change, from its first column.
struct StyleRun {
  uint16_t col = 0U;
  Style style;
};

// A line that went up past the top of the screen. It is the text in UTF-8 and a
// list of runs, not cells, so that it takes little memory. A wide character is
// one character of the text and a NUL byte, and two columns. Blank cells with
// no style at the end of the line are not kept.
struct ScrollLine {
  std::string text;
  std::vector<StyleRun> runs;
  uint16_t cols = 0U;  // the width of the screen when the line went up
};

// The lines that went up, in a ring: when it is full the oldest line goes.
class Scrollback {
 public:
  explicit Scrollback(const size_t i_capacity);

  // Adds a line as the newest.
  void push(const std::span<const Cell> i_cells);

  // Takes the newest line, as i_cols cells. False if there is none.
  bool pop(const uint16_t i_cols, std::vector<Cell>& o_cells);

  // The line at i_index, where 0 is the oldest. i_index must be below size().
  const ScrollLine& line(const size_t i_index) const;

  // The line as cells, i_cols of them: a wider line is cut, a narrower one is
  // filled with blanks.
  static void decode(const ScrollLine& i_line, const uint16_t i_cols,
                     std::vector<Cell>& o_cells);

  size_t size() const { return m_size; }
  size_t capacity() const { return m_lines.size(); }
  void clear();

  // About how many bytes the lines hold.
  size_t memoryBytes() const;

 private:
  std::vector<ScrollLine> m_lines;
  size_t m_first = 0U;  // where the oldest line is
  size_t m_size = 0U;
};

}  // namespace iv::terminal
