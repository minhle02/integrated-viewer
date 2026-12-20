#include "iv/terminal/core/Scrollback.h"

#include <algorithm>
#include <utility>

#include "iv/terminal/core/Utf8.h"

namespace iv::terminal {
namespace {

bool isBlank(const Cell& i_cell) {
  return i_cell.ch == U' ' && i_cell.width == 1U && i_cell.style == Style{};
}

}  // namespace

Scrollback::Scrollback(const size_t i_capacity)
    : m_lines(std::max<size_t>(i_capacity, 1U)) {}

void Scrollback::push(const std::span<const Cell> i_cells) {
  size_t used = i_cells.size();
  while (used > 0U && isBlank(i_cells[used - 1U])) {
    --used;
  }
  size_t slot = 0U;
  if (m_size == m_lines.size()) {
    slot = m_first;
    m_first = (m_first + 1U) % m_lines.size();
  } else {
    slot = (m_first + m_size) % m_lines.size();
    ++m_size;
  }
  ScrollLine& line = m_lines[slot];
  line.text.clear();
  line.runs.clear();
  line.cols = static_cast<uint16_t>(i_cells.size());
  for (size_t col = 0U; col < used; ++col) {
    const Cell& cell = i_cells[col];
    if (cell.width == 0U) {
      continue;  // the right half of a wide character
    }
    if (line.runs.empty() || line.runs.back().style != cell.style) {
      line.runs.push_back({static_cast<uint16_t>(col), cell.style});
    }
    Utf8::append(line.text, cell.ch);
    if (cell.width == 2U) {
      line.text.push_back('\0');
    }
  }
  line.text.shrink_to_fit();
  line.runs.shrink_to_fit();
}

bool Scrollback::pop(const uint16_t i_cols, std::vector<Cell>& o_cells) {
  if (m_size == 0U) {
    return false;
  }
  const size_t slot = (m_first + m_size - 1U) % m_lines.size();
  decode(m_lines[slot], i_cols, o_cells);
  --m_size;
  return true;
}

const ScrollLine& Scrollback::line(const size_t i_index) const {
  return m_lines[(m_first + i_index) % m_lines.size()];
}

void Scrollback::decode(const ScrollLine& i_line, const uint16_t i_cols,
                        std::vector<Cell>& o_cells) {
  o_cells.assign(i_cols, Cell{});
  size_t at = 0U;
  size_t col = 0U;
  size_t run = 0U;
  while (at < i_line.text.size() && col < i_cols) {
    const char32_t ch = Utf8::next(i_line.text, at);
    while (run + 1U < i_line.runs.size() && i_line.runs[run + 1U].col <= col) {
      ++run;
    }
    Cell& cell = o_cells[col];
    cell.ch = ch;
    cell.style = i_line.runs[run].style;
    cell.width = 1U;
    ++col;
    // A wide character has a NUL byte after it in the text.
    if (at < i_line.text.size() && i_line.text[at] == '\0') {
      ++at;
      if (col < i_cols) {
        cell.width = 2U;
        o_cells[col] = Cell{0U, 0U, cell.style};
        ++col;
      } else {
        cell.ch = U' ';  // cut in the middle: a wide character does not fit
        cell.style = Style{};
      }
    }
  }
}

void Scrollback::clear() {
  for (ScrollLine& line : m_lines) {
    line = ScrollLine{};
  }
  m_first = 0U;
  m_size = 0U;
}

size_t Scrollback::memoryBytes() const {
  size_t bytes = m_lines.size() * sizeof(ScrollLine);
  for (const ScrollLine& line : m_lines) {
    bytes += line.text.capacity() + line.runs.capacity() * sizeof(StyleRun);
  }
  return bytes;
}

}  // namespace iv::terminal
