#include "iv/terminal/core/Selection.h"

#include <algorithm>
#include <vector>

#include "iv/terminal/core/Utf8.h"

namespace iv::terminal {
namespace {

bool before(const SelectionPoint i_a, const SelectionPoint i_b) {
  return i_a.row != i_b.row ? i_a.row < i_b.row : i_a.col < i_b.col;
}

// The cells of a row, where i_row counts from the oldest line.
void cellsOf(const Emulator& i_emulator, const int32_t i_row,
             std::vector<Cell>& o_cells) {
  i_emulator.row(i_row - static_cast<int32_t>(i_emulator.scrollbackSize()),
                 o_cells);
}

bool isSpace(const Cell& i_cell) {
  return i_cell.ch == U' ' || i_cell.ch == U'\0' || i_cell.ch == U'\t';
}

}  // namespace

Selection::Range Selection::unitAt(const Emulator& i_emulator,
                                   const SelectionPoint i_point) const {
  const int32_t lastCol = static_cast<int32_t>(i_emulator.size().cols) - 1;
  if (m_unit == SELECTION_UNIT_LINE) {
    return {{i_point.row, 0}, {i_point.row, lastCol}};
  }
  std::vector<Cell> cells;
  cellsOf(i_emulator, i_point.row, cells);
  int32_t col = std::clamp(i_point.col, 0, lastCol);
  // The right half of a wide character belongs to its left half.
  if (cells[static_cast<size_t>(col)].width == 0U && col > 0) {
    --col;
  }
  if (m_unit == SELECTION_UNIT_CHAR) {
    return {{i_point.row, col}, {i_point.row, col}};
  }
  const bool space = isSpace(cells[static_cast<size_t>(col)]);
  int32_t first = col;
  int32_t last = col;
  while (first > 0 && isSpace(cells[static_cast<size_t>(first - 1)]) == space) {
    --first;
  }
  while (last < lastCol &&
         isSpace(cells[static_cast<size_t>(last) + 1U]) == space) {
    ++last;
  }
  return {{i_point.row, first}, {i_point.row, last}};
}

void Selection::start(const Emulator& i_emulator, const SelectionPoint i_point,
                      const SelectionUnit i_unit) {
  m_active = true;
  m_unit = i_unit;
  m_anchor = unitAt(i_emulator, i_point);
  m_range = m_anchor;
}

void Selection::extend(const Emulator& i_emulator,
                       const SelectionPoint i_point) {
  if (!m_active) {
    return;
  }
  const Range now = unitAt(i_emulator, i_point);
  m_range.first =
      before(now.first, m_anchor.first) ? now.first : m_anchor.first;
  m_range.last = before(m_anchor.last, now.last) ? now.last : m_anchor.last;
}

void Selection::selectAll(const Emulator& i_emulator) {
  const auto total = static_cast<int32_t>(i_emulator.scrollbackSize()) +
                     static_cast<int32_t>(i_emulator.size().rows);
  m_active = true;
  m_unit = SELECTION_UNIT_LINE;
  m_anchor = {{0, 0},
              {total - 1, static_cast<int32_t>(i_emulator.size().cols) - 1}};
  m_range = m_anchor;
}

void Selection::clear() { m_active = false; }

bool Selection::contains(const SelectionPoint i_point) const {
  if (!m_active) {
    return false;
  }
  return !before(i_point, m_range.first) && !before(m_range.last, i_point);
}

std::string Selection::text(const Emulator& i_emulator) const {
  if (!m_active) {
    return {};
  }
  std::string out;
  std::vector<Cell> cells;
  const int32_t lastCol = static_cast<int32_t>(i_emulator.size().cols) - 1;
  for (int32_t row = m_range.first.row; row <= m_range.last.row; ++row) {
    cellsOf(i_emulator, row, cells);
    const int32_t from = row == m_range.first.row ? m_range.first.col : 0;
    const int32_t to = row == m_range.last.row ? m_range.last.col : lastCol;
    std::string line;
    for (int32_t col = std::max(from, 0); col <= std::min(to, lastCol); ++col) {
      const Cell& cell = cells[static_cast<size_t>(col)];
      if (cell.width != 0U) {
        Utf8::append(line, cell.ch);
      }
    }
    // The spaces at the end of a row are not text.
    line.erase(line.find_last_not_of(' ') + 1U);
    if (row != m_range.first.row) {
      out.push_back('\n');
    }
    out += line;
  }
  return out;
}

}  // namespace iv::terminal
