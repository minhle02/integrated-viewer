#include "iv/terminal/ui/ScreenView.h"

#include <imgui.h>
#include <imgui_internal.h>  // PlatformImeData

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/terminal/core/Palette.h"
#include "iv/terminal/core/Utf8.h"
#include "iv/terminal/ui/KeyMap.h"
#include "iv/ui/ContextMenu.h"
#include "iv/ui/Theme.h"

namespace iv::terminal {
namespace {

// What the emulator takes of the feed in one frame. libvterm does about
// 27 MB/s, so this costs about 5 ms.
constexpr size_t FEED_BYTES_PER_FRAME = size_t{128} * 1024U;
constexpr size_t SCROLLBACK_LINES = 10000U;
constexpr uint16_t MIN_COLS = 20U;
constexpr uint16_t MIN_ROWS = 5U;
constexpr float PADDING = 8.0F;
constexpr float LINES_PER_NOTCH = 3.0F;
constexpr uint32_t BLINK_MILLISECONDS = 500U;
constexpr uint32_t DRAG_SCROLL_MILLISECONDS = 50U;
// The least time between two sizes of the grid. The shell answers a new size
// with a redraw of its line, made for that size. If the grid is smaller by
// then, the redraw is too long for it, wraps, and leaves a line.
constexpr double RESIZE_SECONDS = 0.15;
constexpr uint32_t CLICKS_FOR_WORD = 2U;
constexpr uint32_t CLICKS_FOR_LINE = 3U;

enum MenuAction : uint8_t {
  MENU_ACTION_COPY = 0,
  MENU_ACTION_PASTE,
  MENU_ACTION_SELECT_ALL,
  MENU_ACTION_CLEAR,
  MENU_ACTION_MAX,
};

Rgb rgbOf(const ui::Color i_color) {
  return {i_color.red, i_color.green, i_color.blue};
}

uint32_t packedOf(const Rgb i_color) {
  return IM_COL32(i_color.red, i_color.green, i_color.blue, 255);
}

// The 16 colors from the marks of the theme: no color stands out more than
// another, and none is the harsh pure one of a terminal.
AnsiColors themeColors(const ui::ThemeId i_mode) {
  const auto token = [i_mode](const ui::ColorToken i_token) {
    return rgbOf(ui::Theme::color(i_mode, i_token));
  };
  const auto mark = [i_mode](const ui::MarkColor i_mark) {
    return rgbOf(ui::Theme::mark(i_mode, i_mark));
  };
  AnsiColors colors;
  const std::array<Rgb, 8> base = {
      token(ui::COLOR_TOKEN_RAISED), mark(ui::MARK_COLOR_RED),
      mark(ui::MARK_COLOR_GREEN),    mark(ui::MARK_COLOR_YELLOW),
      mark(ui::MARK_COLOR_BLUE),     mark(ui::MARK_COLOR_VIOLET),
      mark(ui::MARK_COLOR_TEAL),     token(ui::COLOR_TOKEN_TEXT)};
  for (size_t index = 0U; index < base.size(); ++index) {
    colors.ansi[index] = base[index];
    colors.ansi[index + base.size()] = base[index];
  }
  // Bright black is what programs use for comments: it must be readable.
  colors.ansi[8] = token(ui::COLOR_TOKEN_DIM);
  colors.foreground = token(ui::COLOR_TOKEN_TEXT);
  colors.background = token(ui::COLOR_TOKEN_TABLE);
  return colors;
}

uint32_t tokenPacked(const ui::Look& i_look, const ui::ColorToken i_token) {
  return ui::Theme::packed(ui::Theme::color(i_look.theme, i_token));
}

struct CellMetrics {
  float width = 1.0F;
  float height = 1.0F;
};

CellMetrics metricsOf(const ui::Look& i_look) {
  // Measured at the size that AddText draws with. CalcTextSize after PushFont
  // also applies the global font scale, which AddText does not, and then the
  // cells and the glyphs drift apart along a row.
  const ui::FontRef& font = i_look.fonts.log;
  const char* const sample = "M";
  const ImVec2 size =
      font.font->CalcTextSizeA(font.size, FLT_MAX, 0.0F, sample, sample + 1);
  return CellMetrics{.width = std::max(1.0F, size.x),
                     .height = std::max(1.0F, std::ceil(size.y))};
}

std::string utf8Of(const char32_t i_char) {
  std::string text;
  Utf8::append(text, i_char);
  return text;
}

}  // namespace

ScreenView::ScreenView(Feed& o_feed, ScreenHooks i_hooks)
    : m_feed(o_feed),
      m_hooks(std::move(i_hooks)),
      m_emulator(80U, 24U, SCROLLBACK_LINES) {}

std::string ScreenView::rowText(const int32_t i_row) const {
  std::vector<Cell> cells;
  m_emulator.row(i_row, cells);
  std::string text;
  for (const Cell& cell : cells) {
    if (cell.width != 0U) {
      Utf8::append(text, cell.ch);
    }
  }
  const size_t end = text.find_last_not_of(' ');
  text.erase(end == std::string::npos ? 0U : end + 1U);
  return text;
}

bool ScreenView::blank() const {
  const Cursor cursor = m_emulator.cursor();
  return m_emulator.scrollbackSize() == 0U && cursor.row == 0U &&
         cursor.col == 0U && rowText(0).empty() && !m_feed.waiting();
}

void ScreenView::takeFeed() {
  const size_t before = m_emulator.scrollbackSize();
  for (Piece& piece : m_feed.take(FEED_BYTES_PER_FRAME)) {
    if (piece.kind == PIECE_KIND_RESET) {
      m_emulator.reset();
      m_selection.clear();
      m_scroll = 0U;
    } else if (piece.kind == PIECE_KIND_NOTE) {
      m_emulator.note(piece.text, piece.error);
    } else {
      m_emulator.feed(piece.bytes);
    }
  }
  const size_t after = m_emulator.scrollbackSize();
  if (m_scroll > 0U && after > before) {
    // Keep the lines in view where they are.
    m_scroll += after - before;
  }
  m_scroll = std::min(m_scroll, after);
  if (m_emulator.altScreen()) {
    m_scroll = 0U;
  }
  if (m_feed.waiting() && m_hooks.wake) {
    m_hooks.wake();
  }
}

SelectionPoint ScreenView::pointAt(const Position& i_mouse) const {
  const CellSize size = m_emulator.size();
  const auto col = std::clamp(
      static_cast<int32_t>(std::floor((i_mouse.x - m_origin.x) / m_cellWidth)),
      0, static_cast<int32_t>(size.cols) - 1);
  const auto viewRow = std::clamp(
      static_cast<int32_t>(std::floor((i_mouse.y - m_origin.y) / m_cellHeight)),
      0, static_cast<int32_t>(size.rows) - 1);
  const int32_t emulatorRow = viewRow - static_cast<int32_t>(m_scroll);
  return {emulatorRow + static_cast<int32_t>(m_emulator.scrollbackSize()), col};
}

void ScreenView::send(const std::string& i_bytes,
                      const mvu::Dispatch<TerminalMsg>& i_dispatch) {
  if (!i_bytes.empty()) {
    i_dispatch.send(Typed{i_bytes});
  }
}

void ScreenView::paint(const TerminalState& /*i_state*/, const ui::Look& i_look,
                       const float i_originX, const float i_originY) {
  const AnsiColors theme = themeColors(i_look.theme);
  const CellSize size = m_emulator.size();
  ImDrawList& list = *ImGui::GetWindowDrawList();
  const ui::FontRef& regular = i_look.fonts.log;
  const ui::FontRef& strong = i_look.fonts.logStrong;
  const uint32_t selectedBg = tokenPacked(i_look, ui::COLOR_TOKEN_SELECTED);
  const uint32_t selectedFg = tokenPacked(i_look, ui::COLOR_TOKEN_TEXT);
  const bool selecting = !m_selection.empty();
  const auto total = static_cast<int32_t>(m_emulator.scrollbackSize());

  std::string run;
  for (uint16_t viewRow = 0U; viewRow < size.rows; ++viewRow) {
    const int32_t emulatorRow =
        static_cast<int32_t>(viewRow) - static_cast<int32_t>(m_scroll);
    m_emulator.row(emulatorRow, m_cells);
    const float top = i_originY + static_cast<float>(viewRow) * m_cellHeight;

    // The background goes first, in stretches of one color.
    uint32_t stretchColor = 0U;
    float stretchStart = 0.0F;
    float stretchEnd = 0.0F;
    const auto flushStretch = [&] {
      if (stretchEnd > stretchStart) {
        list.AddRectFilled(ImVec2(stretchStart, top),
                           ImVec2(stretchEnd, top + m_cellHeight),
                           stretchColor);
      }
      stretchStart = stretchEnd = 0.0F;
    };
    std::vector<uint32_t> foregrounds(m_cells.size());
    for (size_t col = 0U; col < m_cells.size(); ++col) {
      const Cell& cell = m_cells[col];
      const bool chosen =
          selecting && m_selection.contains(
                           {emulatorRow + total, static_cast<int32_t>(col)});
      Rgb fg = Palette::resolve(cell.style.fg, theme, true);
      Rgb bg = Palette::resolve(cell.style.bg, theme, false);
      if (cell.style.reverse) {
        std::swap(fg, bg);
      }
      const bool plain = cell.style.bg.kind == COLOR_KIND_DEFAULT &&
                         !cell.style.reverse && !chosen;
      foregrounds[col] = chosen ? selectedFg : packedOf(fg);
      if (plain) {
        flushStretch();
        continue;
      }
      const uint32_t color = chosen ? selectedBg : packedOf(bg);
      const float left = i_originX + static_cast<float>(col) * m_cellWidth;
      if (stretchEnd > stretchStart && color == stretchColor &&
          std::abs(stretchEnd - left) < 0.01F) {
        stretchEnd = left + m_cellWidth;
      } else {
        flushStretch();
        stretchColor = color;
        stretchStart = left;
        stretchEnd = left + m_cellWidth;
      }
    }
    flushStretch();

    // Then the text, in runs of ASCII with one color and weight. Any other
    // character goes alone to its own cell, so that a font that is not
    // monospaced cannot move the rest of the row.
    run.clear();
    size_t runStart = 0U;
    uint32_t runColor = 0U;
    bool runBold = false;
    const auto flushRun = [&] {
      if (!run.empty()) {
        const ui::FontRef& font = runBold ? strong : regular;
        list.AddText(
            font.font, font.size,
            ImVec2(i_originX + static_cast<float>(runStart) * m_cellWidth, top),
            runColor, run.c_str(), run.c_str() + run.size());
      }
      run.clear();
    };
    for (size_t col = 0U; col < m_cells.size(); ++col) {
      const Cell& cell = m_cells[col];
      if (cell.width == 0U) {
        continue;
      }
      const float left = i_originX + static_cast<float>(col) * m_cellWidth;
      const float right = left + static_cast<float>(cell.width) * m_cellWidth;
      if (cell.style.underline) {
        list.AddLine(ImVec2(left, top + m_cellHeight - 1.0F),
                     ImVec2(right, top + m_cellHeight - 1.0F),
                     foregrounds[col]);
      }
      if (cell.style.strike) {
        list.AddLine(ImVec2(left, top + m_cellHeight / 2.0F),
                     ImVec2(right, top + m_cellHeight / 2.0F),
                     foregrounds[col]);
      }
      const bool blank = cell.ch == U' ' || cell.ch == U'\0';
      const bool ascii = cell.ch < 0x7fU;
      if (blank && run.empty()) {
        continue;
      }
      if (!ascii) {
        flushRun();
        const std::string text = utf8Of(cell.ch);
        const ui::FontRef& font = cell.style.bold ? strong : regular;
        list.AddText(font.font, font.size, ImVec2(left, top), foregrounds[col],
                     text.c_str(), text.c_str() + text.size());
        continue;
      }
      if (!run.empty() &&
          (foregrounds[col] != runColor || cell.style.bold != runBold)) {
        flushRun();
        if (blank) {
          continue;
        }
      }
      if (run.empty()) {
        runStart = col;
        runColor = foregrounds[col];
        runBold = cell.style.bold;
      }
      run.push_back(blank ? ' ' : static_cast<char>(cell.ch));
    }
    flushRun();
  }

  // The cursor: a block while the screen has the keyboard, else an outline.
  const Cursor cursor = m_emulator.cursor();
  if (cursor.visible && m_scroll == 0U && cursor.row < size.rows &&
      cursor.col < size.cols) {
    const float left = i_originX + static_cast<float>(cursor.col) * m_cellWidth;
    const float top = i_originY + static_cast<float>(cursor.row) * m_cellHeight;
    const ImVec2 first(left, top);
    const ImVec2 last(left + m_cellWidth, top + m_cellHeight);
    const uint32_t color = tokenPacked(i_look, ui::COLOR_TOKEN_TEXT);
    if (m_focused) {
      const bool on = !cursor.blinks || std::fmod(ImGui::GetTime(), 1.0) < 0.5;
      if (m_hooks.redrawWithin && cursor.blinks) {
        m_hooks.redrawWithin(BLINK_MILLISECONDS);
      }
      if (on) {
        list.AddRectFilled(first, last, color);
        m_emulator.row(static_cast<int32_t>(cursor.row), m_cells);
        const char32_t ch = m_cells[cursor.col].ch;
        if (ch != U' ' && ch != U'\0') {
          const std::string text = utf8Of(ch);
          list.AddText(regular.font, regular.size, first,
                       tokenPacked(i_look, ui::COLOR_TOKEN_TABLE), text.c_str(),
                       text.c_str() + text.size());
        }
      }
    } else {
      list.AddRect(first, last, color);
    }
  }
}

void ScreenView::menu(const TerminalState& i_state, const ui::Look& i_look,
                      const bool i_open,
                      const mvu::Dispatch<TerminalMsg>& i_dispatch) {
  const bool running = std::holds_alternative<ShellRunning>(i_state.phase);
  std::vector<ui::MenuItem> items;
  std::vector<MenuAction> actions;
  items.push_back({.label = "Copy", .disabled = m_selection.empty()});
  actions.push_back(MENU_ACTION_COPY);
  if (m_hooks.menuPaste) {
    items.push_back({.label = "Paste", .disabled = !running});
    actions.push_back(MENU_ACTION_PASTE);
  }
  items.push_back({.label = "Select all", .separated = true});
  actions.push_back(MENU_ACTION_SELECT_ALL);
  items.push_back({.label = "Clear scrollback"});
  actions.push_back(MENU_ACTION_CLEAR);

  const auto result = ui::ContextMenu::draw(
      {.id = "screen-menu", .open = i_open, .items = items}, i_look);
  if (!result.chosen) {
    return;
  }
  switch (actions[*result.chosen]) {
    case MENU_ACTION_COPY:
      if (m_hooks.setClipboard) {
        m_hooks.setClipboard(m_selection.text(m_emulator));
      }
      break;
    case MENU_ACTION_PASTE:
      send(m_emulator.paste(ImGui::GetClipboardText() != nullptr
                                ? ImGui::GetClipboardText()
                                : ""),
           i_dispatch);
      break;
    case MENU_ACTION_SELECT_ALL:
      m_selection.selectAll(m_emulator);
      break;
    case MENU_ACTION_CLEAR:
      m_emulator.clearScrollback();
      m_selection.clear();
      m_scroll = 0U;
      break;
    case MENU_ACTION_MAX:
      break;
  }
}

void ScreenView::input(const TerminalState& i_state, const float i_originX,
                       const float i_originY,
                       const mvu::Dispatch<TerminalMsg>& i_dispatch) {
  const ImGuiIO& io = ImGui::GetIO();
  const bool running = std::holds_alternative<ShellRunning>(i_state.phase);
  const CellSize size = m_emulator.size();

  // The wheel moves through the scrollback. A full-screen program has none.
  if (ImGui::IsItemHovered() && io.MouseWheel != 0.0F &&
      !m_emulator.altScreen()) {
    const float lines = std::round(io.MouseWheel * LINES_PER_NOTCH);
    const auto top = static_cast<float>(m_emulator.scrollbackSize());
    m_scroll = static_cast<size_t>(
        std::clamp(static_cast<float>(m_scroll) + lines, 0.0F, top));
  }

  // The mouse selects. A click alone selects nothing: the drag does.
  if (ImGui::IsItemActivated() && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
    const SelectionPoint point = pointAt({io.MousePos.x, io.MousePos.y});
    const auto clicks = static_cast<uint32_t>(io.MouseClickedCount[0]);
    m_selection.clear();
    m_dragging = true;
    m_pressAt = point;
    if (clicks >= CLICKS_FOR_LINE) {
      m_selection.start(m_emulator, point, SELECTION_UNIT_LINE);
    } else if (clicks == CLICKS_FOR_WORD) {
      m_selection.start(m_emulator, point, SELECTION_UNIT_WORD);
    }
  }
  if (m_dragging && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
    const SelectionPoint point = pointAt({io.MousePos.x, io.MousePos.y});
    if (m_selection.empty() && m_pressAt && point != *m_pressAt) {
      m_selection.start(m_emulator, *m_pressAt, SELECTION_UNIT_CHAR);
    }
    if (!m_selection.empty()) {
      m_selection.extend(m_emulator, point);
    }
    // Past the top or the bottom of the screen, it moves on by itself.
    const float bottom =
        i_originY + static_cast<float>(size.rows) * m_cellHeight;
    if (io.MousePos.y < i_originY && m_scroll < m_emulator.scrollbackSize()) {
      ++m_scroll;
      if (m_hooks.redrawWithin) {
        m_hooks.redrawWithin(DRAG_SCROLL_MILLISECONDS);
      }
    } else if (io.MousePos.y > bottom && m_scroll > 0U) {
      --m_scroll;
      if (m_hooks.redrawWithin) {
        m_hooks.redrawWithin(DRAG_SCROLL_MILLISECONDS);
      }
    }
  } else {
    m_dragging = false;
  }

  if (!m_focused) {
    return;
  }
  // The system sends typed characters only while text input is on, and the
  // backend turns it on only for a text field. So the screen asks for it as a
  // text field does, each frame that it has the focus.
  ImGuiPlatformImeData& ime = ImGui::GetCurrentContext()->PlatformImeData;
  ime.WantTextInput = true;
  ime.InputPos = ImVec2(i_originX, i_originY);
  ime.ViewportId = ImGui::GetMainViewport()->ID;

  const KeyInput keys = KeyMap::frame(!m_selection.empty());
  if (keys.copy && !m_selection.empty() && m_hooks.setClipboard) {
    m_hooks.setClipboard(m_selection.text(m_emulator));
  }
  if (!running) {
    return;
  }
  std::string bytes;
  if (keys.paste) {
    const char* const clip = ImGui::GetClipboardText();
    bytes += m_emulator.paste(clip != nullptr ? clip : "");
  }
  for (const KeyPress& press : keys.keys) {
    bytes += m_emulator.key(press.key, press.mods);
  }
  for (const std::string& letter : keys.controls) {
    Mods mods = KeyMap::mods();
    mods.ctrl = true;
    bytes += m_emulator.text(letter, mods);
  }
  if (!keys.text.empty()) {
    bytes += m_emulator.text(keys.text, KeyMap::mods());
  }
  if (!bytes.empty()) {
    // Typing returns to the bottom, and ends the selection.
    m_scroll = 0U;
    m_selection.clear();
    send(bytes, i_dispatch);
  }
}

void ScreenView::draw(const TerminalState& i_state, const ui::Look& i_look,
                      const mvu::Dispatch<TerminalMsg>& i_dispatch) {
  takeFeed();
  const CellMetrics metrics = metricsOf(i_look);
  m_cellWidth = metrics.width;
  m_cellHeight = metrics.height;

  const ImVec2 at = ImGui::GetCursorScreenPos();
  const ImVec2 space = ImGui::GetContentRegionAvail();
  const auto cols = static_cast<uint16_t>(
      std::clamp(std::floor((space.x - 2.0F * PADDING) / m_cellWidth),
                 static_cast<float>(MIN_COLS), 1000.0F));
  const auto rows = static_cast<uint16_t>(
      std::clamp(std::floor((space.y - 2.0F * PADDING) / m_cellHeight),
                 static_cast<float>(MIN_ROWS), 1000.0F));
  if (const CellSize want{cols, rows}; m_emulator.size() != want) {
    const double now = ImGui::GetTime();
    const double wait = m_resizedAt + RESIZE_SECONDS - now;
    if (!m_sent || wait <= 0.0) {
      m_emulator.resize(cols, rows);
      m_scroll = std::min(m_scroll, m_emulator.scrollbackSize());
      m_resizedAt = now;
    } else if (m_hooks.redrawWithin) {
      m_hooks.redrawWithin(static_cast<uint32_t>(wait * 1000.0) + 1U);
    }
  }
  // The shell gets the size of the grid, not the size of the window.
  const CellSize grid = m_emulator.size();
  if (!m_sent || m_sent->cols != grid.cols || m_sent->rows != grid.rows) {
    m_sent = ScreenSized{grid.cols, grid.rows};
    i_dispatch.send(*m_sent);
  }
  if (i_state.focusRequest != m_focusSeen) {
    m_focusSeen = i_state.focusRequest;
    m_scroll = 0U;
    ImGui::SetKeyboardFocusHere();
  }

  ImGui::InvisibleButton("screen", space);
  m_focused = ImGui::IsItemFocused();
  const bool openMenu =
      ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right);
  const float originX = at.x + PADDING;
  const float originY = at.y + PADDING;
  m_origin = {originX, originY};

  // Answers to the shell's questions, such as where the cursor is.
  if (const std::string answers = m_emulator.takeAnswers();
      !answers.empty() && std::holds_alternative<ShellRunning>(i_state.phase)) {
    send(answers, i_dispatch);
  }

  input(i_state, originX, originY, i_dispatch);
  ImGui::PushClipRect(at, ImVec2(at.x + space.x, at.y + space.y), true);
  paint(i_state, i_look, originX, originY);
  ImGui::PopClipRect();
  menu(i_state, i_look, openMenu, i_dispatch);
}

}  // namespace iv::terminal
