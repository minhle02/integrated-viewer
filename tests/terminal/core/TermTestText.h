#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <vector>

#include "iv/terminal/core/Emulator.h"
#include "iv/terminal/core/Utf8.h"

namespace iv::terminal {

// Helpers for the tests of the terminal core: bytes in, and the text of a row.
class TermTestText {
 public:
  static void feed(Emulator& o_emulator, const std::string& i_text) {
    o_emulator.feed(std::as_bytes(std::span(i_text)));
  }

  // The characters of a row, with the spaces at its end cut.
  static std::string row(const Emulator& i_emulator, const int32_t i_row) {
    std::vector<Cell> cells;
    i_emulator.row(i_row, cells);
    std::string text;
    for (const Cell& cell : cells) {
      if (cell.width != 0U) {
        Utf8::append(text, cell.ch);
      }
    }
    text.erase(text.find_last_not_of(' ') + 1U);
    return text;
  }

  // A place on the screen: a row, which is negative in the scrollback, and a
  // column.
  struct At {
    int32_t row = 0;
    size_t col = 0U;
  };

  static Cell cell(const Emulator& i_emulator, const At& i_at) {
    std::vector<Cell> cells;
    i_emulator.row(i_at.row, cells);
    return cells[i_at.col];
  }
};

}  // namespace iv::terminal
