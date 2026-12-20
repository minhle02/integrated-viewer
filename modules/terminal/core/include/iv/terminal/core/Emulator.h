#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "iv/terminal/core/Cell.h"
#include "iv/terminal/core/Key.h"

namespace iv::terminal {

// Where the cursor is, on the screen.
struct Cursor {
  uint16_t row = 0U;
  uint16_t col = 0U;
  bool visible = true;
  bool blinks = true;
};

// The screen of a terminal and its scrollback. It is libvterm, with a class
// around it. It does not know ADB or Dear ImGui, and only one thread uses it:
// libvterm is not thread-safe.
class Emulator {
 public:
  // i_scrollbackLines is how many lines that went up the emulator keeps.
  Emulator(const uint16_t i_cols, const uint16_t i_rows,
           const size_t i_scrollbackLines);
  ~Emulator();
  Emulator(const Emulator&) = delete;
  Emulator& operator=(const Emulator&) = delete;

  // Takes what the shell wrote.
  void feed(const std::span<const std::byte> i_bytes);

  // Shows a line of the app on the screen, after the text there is. The text
  // is faint, or red if i_error. The cursor and the style of the shell's text
  // are kept.
  void note(const std::string& i_text, const bool i_error);

  // Clears the screen and the scrollback. The size stays.
  void reset();

  // Clears the scrollback only.
  void clearScrollback();

  void resize(const uint16_t i_cols, const uint16_t i_rows);

  // What to send the shell for a key, a text of the user, or a paste. In an
  // application cursor mode the arrows differ, so the answer follows what the
  // program asked.
  std::string key(const Key i_key, const Mods i_mods);
  std::string text(const std::string& i_utf8, const Mods i_mods = {});
  std::string paste(const std::string& i_utf8);

  // The answers to what the shell asked, such as the cursor position. They
  // come out of feed, and wait here until taken.
  std::string takeAnswers();

  CellSize size() const;
  Cursor cursor() const;

  // The cells of a row. A row of the screen is 0 to rows - 1. A line of the
  // scrollback is negative: -1 is the newest. o_cells has size().cols cells.
  void row(const int32_t i_row, std::vector<Cell>& o_cells) const;

  // How many lines of the scrollback there are.
  size_t scrollbackSize() const;

  // About how many bytes the scrollback holds.
  size_t scrollbackBytes() const;

  // Grows at each change that a view must draw.
  uint64_t version() const;

  // Whether a full-screen program, such as vi, runs on the alternate screen.
  bool altScreen() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> m_impl;
};

}  // namespace iv::terminal
