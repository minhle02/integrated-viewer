#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "iv/mvu/Dispatch.h"
#include "iv/terminal/app/TerminalMsg.h"
#include "iv/terminal/app/TerminalState.h"
#include "iv/terminal/core/Cell.h"
#include "iv/terminal/core/Emulator.h"
#include "iv/terminal/core/Feed.h"
#include "iv/terminal/core/Selection.h"
#include "iv/ui/Look.h"

namespace iv::terminal {

// A place in the window, in Dear ImGui's units.
struct Position {
  float x = 0.0F;
  float y = 0.0F;
};

// What the screen needs of the window.
struct ScreenHooks {
  // Puts UTF-8 text on the clipboard.
  std::function<void(const std::string&)> setClipboard;
  // Makes the window draw again within that many milliseconds.
  std::function<void(uint32_t)> redrawWithin;
  // Makes the window draw again. Used while output waits in the feed.
  std::function<void()> wake;
  // The menu has Paste. A browser gives the clipboard in a paste event only.
  bool menuPaste = true;
};

// The screen of the shell: it takes what waits in the feed into the emulator,
// draws the cells, and turns the mouse and the keyboard into messages. It is
// the only user of the emulator, and the UI thread is the only caller.
class ScreenView {
 public:
  // i_feed must outlive this object.
  ScreenView(Feed& o_feed, ScreenHooks i_hooks);

  // Draws in the space that is left in the window.
  void draw(const TerminalState& i_state, const ui::Look& i_look,
            const mvu::Dispatch<TerminalMsg>& i_dispatch);

  // For tests: the text of a row of the screen, with no trailing spaces.
  std::string rowText(const int32_t i_row) const;
  CellSize size() const { return m_emulator.size(); }
  bool focused() const { return m_focused; }
  // Nothing was written on the screen, and the scrollback is empty.
  bool blank() const;
  size_t scrolled() const { return m_scroll; }

 private:
  void takeFeed();
  void paint(const TerminalState& i_state, const ui::Look& i_look,
             const float i_originX, const float i_originY);
  void input(const TerminalState& i_state, const float i_originX,
             const float i_originY,
             const mvu::Dispatch<TerminalMsg>& i_dispatch);
  void menu(const TerminalState& i_state, const ui::Look& i_look,
            const bool i_open, const mvu::Dispatch<TerminalMsg>& i_dispatch);
  SelectionPoint pointAt(const Position& i_mouse) const;
  void send(const std::string& i_bytes,
            const mvu::Dispatch<TerminalMsg>& i_dispatch);

  Feed& m_feed;
  ScreenHooks m_hooks;
  Emulator m_emulator;
  Selection m_selection;
  std::vector<Cell> m_cells;  // scratch for one row
  Position m_origin;          // where the top left cell is
  float m_cellWidth = 8.0F;
  float m_cellHeight = 16.0F;
  size_t m_scroll = 0U;  // lines above the bottom
  bool m_focused = false;
  uint64_t m_focusSeen = 0U;
  std::optional<ScreenSized> m_sent;
  double m_resizedAt = 0.0;  // ImGui time of the last size of the grid
  std::optional<SelectionPoint> m_pressAt;
  bool m_dragging = false;
};

}  // namespace iv::terminal
