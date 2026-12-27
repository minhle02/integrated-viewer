// The table is drawn by Dear ImGui without a window or a renderer, and given
// mouse and key events as a backend would.

#include <imgui.h>

#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <vector>

#include "iv/ui/TableScroll.h"
#include "iv/ui/Theme.h"
#include "iv/ui/UserPalette.h"
#include "iv/ui/VirtualTable.h"

namespace iv::ui {
namespace {

constexpr float WIDTH = 800.0F;
constexpr float HEIGHT = 600.0F;
constexpr uint64_t HUGE_COUNT = 75'000'000U;
constexpr std::array<TableColumn, 2> COLUMNS = {
    TableColumn{"Line", 80.0F, TEXT_ALIGN_RIGHT, true, false},
    TableColumn{"Message"}};

// Rows that arrive up to a limit, and a note of what was asked for.
class Rows final : public TableSource {
 public:
  uint64_t rowCount() const override { return m_count; }

  std::optional<RowStyle> style(const uint64_t i_row) const override {
    m_styled.insert(i_row);
    if (i_row >= m_arrived) {
      return std::nullopt;
    }
    return m_style;
  }

  TableCell cell(const CellId& i_cell) const override {
    m_read.insert(i_cell.row);
    return {"text", {}, m_paints};
  }

  void setCount(const uint64_t i_count) { m_count = i_count; }
  void setArrived(const uint64_t i_arrived) { m_arrived = i_arrived; }
  void setStyle(const RowStyle& i_style) { m_style = i_style; }
  void setPaints(const std::vector<TextPaint>& i_paints) {
    m_paints = i_paints;
  }
  void forget() {
    m_styled.clear();
    m_read.clear();
  }
  const std::set<uint64_t>& styled() const { return m_styled; }
  const std::set<uint64_t>& read() const { return m_read; }

 private:
  uint64_t m_count = HUGE_COUNT;
  uint64_t m_arrived = HUGE_COUNT;
  RowStyle m_style;
  std::vector<TextPaint> m_paints;
  mutable std::set<uint64_t> m_styled;
  mutable std::set<uint64_t> m_read;
};

// A Dear ImGui context holding one table that fills it, and what a view would
// keep for it from frame to frame.
class Screen {
 public:
  Screen() {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendFlags = ImGuiBackendFlags_RendererHasTextures;
    io.DisplaySize = ImVec2(WIDTH, HEIGHT);
    // So that Ctrl is the command key on every system the tests run on.
    io.ConfigMacOSXBehaviors = false;
    ImFont* const font = io.Fonts->AddFontDefault();
    const FontRef face{font, 13.0F};
    m_look.fonts = {face, face, face, face};
  }
  Screen(const Screen&) = delete;
  Screen& operator=(const Screen&) = delete;
  ~Screen() { ImGui::DestroyContext(); }

  TableResult frame() {
    ImGui::GetIO().DeltaTime = 1.0F / 60.0F;
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
    ImGui::SetNextWindowSize(ImVec2(WIDTH, HEIGHT));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
    ImGui::Begin("screen", nullptr, ImGuiWindowFlags_NoDecoration);
    TableSpec spec;
    spec.columns = columns;
    spec.scroll = m_scroll;
    spec.selection = m_selection;
    spec.jumpTo = jumpTo;
    const TableResult result = VirtualTable::draw(spec, rows, m_look, m_memory);
    ImGui::End();
    ImGui::PopStyleVar();
    // Render ends the frame too, and gives what every window drew.
    ImGui::Render();
    drawn.clear();
    for (const ImDrawList* const list : ImGui::GetDrawData()->CmdLists) {
      for (const ImDrawVert& vertex : list->VtxBuffer) {
        ++drawn[vertex.col];
      }
    }
    jumpTo.reset();
    m_scroll = result.scroll;
    m_selection = result.selection;
    if (result.copy) {
      copied = result.copy;
    }
    if (result.pressed) {
      pressed = result.pressed;
    }
    menus += result.menu ? 1U : 0U;
    if (result.resize) {
      columns.at(result.resize->column).width = result.resize->width;
    }
    return result;
  }

  // Frames enough for every event given so far to be taken in.
  TableResult settle() {
    TableResult result = frame();
    for (uint32_t i = 0U; i < 4U; ++i) {
      result = frame();
    }
    return result;
  }

  // A press and release of the left button at a place.
  TableResult clickAt(const float i_x, const float i_y) {
    ImGui::GetIO().AddMousePosEvent(i_x, i_y);
    settle();
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    return settle();
  }

  TableResult rightClickAt(const float i_x, const float i_y) {
    ImGui::GetIO().AddMousePosEvent(i_x, i_y);
    settle();
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Right, true);
    settle();
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Right, false);
    return settle();
  }

  TableResult press(const ImGuiKey i_key) {
    ImGui::GetIO().AddKeyEvent(i_key, true);
    ImGui::GetIO().AddKeyEvent(i_key, false);
    return settle();
  }

  void hold(const ImGuiKey i_modifier, const bool i_down) {
    ImGui::GetIO().AddKeyEvent(i_modifier, i_down);
    settle();
  }

  Rows rows;
  std::array<TableColumn, 2> columns = COLUMNS;
  std::optional<uint64_t> jumpTo;
  std::optional<std::vector<RowRange>> copied;
  std::optional<uint64_t> pressed;
  uint32_t menus = 0U;  // right-clicks that asked for a menu
  // The colors of the last frame, and how many vertices had each.
  std::map<uint32_t, size_t> drawn;

 private:
  Look m_look;
  ScrollState m_scroll;
  std::optional<TableSelection> m_selection;
  TableMemory m_memory;
};

// The body begins under the header; the scrollbar is at the right.
constexpr float OVER_ROWS_X = 200.0F;
constexpr float OVER_BAR_X = WIDTH - SCROLLBAR_WIDTH / 2.0F;
constexpr double ROWS_IN_VIEW = (HEIGHT - TABLE_HEADER_HEIGHT) / ROW_HEIGHT;

TEST_CASE("Only the rows in view are asked for, of 75 million") {
  Screen screen;
  screen.settle();
  screen.rows.forget();
  const TableResult result = screen.frame();

  REQUIRE(result.visible.first == 0U);
  REQUIRE(result.visible.count == 29U);  // 28.8 fit
  REQUIRE(screen.rows.styled().size() == result.visible.count);
  REQUIRE(screen.rows.read().size() == result.visible.count);
  REQUIRE(*screen.rows.styled().rbegin() == 28U);
}

TEST_CASE("The cells of a row that has not arrived are not asked for") {
  Screen screen;
  screen.rows.setArrived(10U);
  screen.settle();
  REQUIRE(screen.rows.styled().size() > 10U);
  REQUIRE(*screen.rows.read().rbegin() == 9U);
}

TEST_CASE("The wheel scrolls the rows under the mouse") {
  Screen screen;
  screen.settle();
  ImGui::GetIO().AddMousePosEvent(OVER_ROWS_X, 300.0F);
  screen.settle();
  ImGui::GetIO().AddMouseWheelEvent(0.0F, -1.0F);
  REQUIRE(screen.settle().scroll.position.row == 3U);
}

TEST_CASE("The keys scroll a table that has been clicked") {
  Screen screen;
  screen.settle();
  ImGui::GetIO().AddMousePosEvent(OVER_ROWS_X, 300.0F);
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  screen.settle();

  ImGui::GetIO().AddKeyEvent(ImGuiKey_End, true);
  ImGui::GetIO().AddKeyEvent(ImGuiKey_End, false);
  const TableResult end = screen.settle();
  REQUIRE(end.visible.first + end.visible.count == HUGE_COUNT);
  REQUIRE(end.scroll.following);

  ImGui::GetIO().AddKeyEvent(ImGuiKey_Home, true);
  ImGui::GetIO().AddKeyEvent(ImGuiKey_Home, false);
  const TableResult home = screen.settle();
  REQUIRE(home.scroll.position.row == 0U);
  REQUIRE(!home.scroll.following);
}

// The middle of a row of the view, when the first row is at its top.
float rowY(const uint32_t i_row) {
  return TABLE_HEADER_HEIGHT + ROW_HEIGHT * static_cast<float>(i_row) +
         ROW_HEIGHT / 2.0F;
}

TableSelection selected(const TableResult& i_result) {
  if (!i_result.selection) {
    throw std::logic_error("nothing selected");
  }
  return *i_result.selection;
}

TEST_CASE("A click selects a row, and Shift-click a range") {
  Screen screen;
  screen.settle();
  TableSelection selection = selected(screen.clickAt(OVER_ROWS_X, rowY(3U)));
  REQUIRE(selection.anchor == 3U);
  REQUIRE(selection.cursor == 3U);

  screen.hold(ImGuiMod_Shift, true);
  selection = selected(screen.clickAt(OVER_ROWS_X, rowY(7U)));
  REQUIRE(selection.anchor == 3U);
  REQUIRE(selection.cursor == 7U);
}

TEST_CASE("A right-click asks for a menu about the row under it") {
  Screen screen;
  screen.settle();
  const TableResult result = screen.rightClickAt(OVER_ROWS_X, rowY(3U));
  REQUIRE(screen.menus == 1U);
  REQUIRE(selected(result).anchor == 3U);
  REQUIRE(selected(result).cursor == 3U);
  // It is not a click on the row.
  REQUIRE(!screen.pressed.has_value());
}

TEST_CASE("A right-click keeps a selection that has its row, else replaces") {
  Screen screen;
  screen.settle();
  screen.clickAt(OVER_ROWS_X, rowY(2U));
  screen.hold(ImGuiMod_Shift, true);
  screen.clickAt(OVER_ROWS_X, rowY(5U));
  screen.hold(ImGuiMod_Shift, false);

  TableResult result = screen.rightClickAt(OVER_ROWS_X, rowY(4U));
  REQUIRE(selected(result).anchor == 2U);
  REQUIRE(selected(result).cursor == 5U);
  result = screen.rightClickAt(OVER_ROWS_X, rowY(9U));
  REQUIRE(selected(result).anchor == 9U);
  REQUIRE(selected(result).cursor == 9U);
  REQUIRE(screen.menus == 2U);
}

TEST_CASE("A right-click where there is no row asks for nothing") {
  Screen screen;
  screen.rows.setCount(5U);
  screen.settle();
  const TableResult result = screen.rightClickAt(OVER_ROWS_X, rowY(9U));
  REQUIRE(screen.menus == 0U);
  REQUIRE(!result.selection.has_value());
}

// Presses on a row and moves with the button held. The button stays down.
TableResult dragFrom(Screen& o_screen, const float i_from, const float i_to) {
  ImGui::GetIO().AddMousePosEvent(OVER_ROWS_X, i_from);
  o_screen.settle();
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  o_screen.settle();
  ImGui::GetIO().AddMousePosEvent(OVER_ROWS_X, i_to);
  return o_screen.settle();
}

TEST_CASE("Dragging selects the rows passed over, either way") {
  Screen screen;
  screen.settle();
  const TableResult down = dragFrom(screen, rowY(3U), rowY(8U));
  REQUIRE(selected(down).anchor == 3U);
  REQUIRE(selected(down).cursor == 8U);
  REQUIRE(!down.animating);

  ImGui::GetIO().AddMousePosEvent(OVER_ROWS_X, rowY(1U));
  const TableResult up = screen.settle();
  REQUIRE(selected(up).anchor == 3U);
  REQUIRE(selected(up).cursor == 1U);
}

TEST_CASE("A press that barely moves selects one row") {
  Screen screen;
  screen.settle();
  const TableResult result = dragFrom(screen, rowY(3U), rowY(3U) + 2.0F);
  REQUIRE(selected(result).anchor == 3U);
  REQUIRE(selected(result).cursor == 3U);
}

TEST_CASE("Dragging below the rows scrolls them until the button is let go") {
  Screen screen;
  screen.settle();
  const TableResult first = dragFrom(screen, rowY(3U), HEIGHT + 100.0F);
  REQUIRE(first.animating);
  REQUIRE(first.scroll.position.row > 0U);
  REQUIRE(!first.scroll.following);

  const TableResult later = screen.settle();
  REQUIRE(later.scroll.position.row > first.scroll.position.row);
  REQUIRE(selected(later).anchor == 3U);
  REQUIRE(selected(later).cursor ==
          later.visible.first + later.visible.count - 1U);

  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  const TableResult released = screen.settle();
  REQUIRE(!released.animating);
  REQUIRE(screen.settle().scroll.position.row == released.scroll.position.row);
}

TEST_CASE("Dragging above the rows scrolls up, and stops at the first row") {
  Screen screen;
  screen.jumpTo = 100U;
  screen.settle();
  TableResult result = dragFrom(screen, rowY(3U), -200.0F);
  REQUIRE(result.animating);
  for (uint32_t i = 0U; i < 20U; ++i) {
    result = screen.settle();
  }
  REQUIRE(result.scroll.position.row == 0U);
  REQUIRE(selected(result).cursor == 0U);
  // Nothing left to scroll, so no more frames are needed.
  REQUIRE(!result.animating);
}

TEST_CASE("The arrows move the selection, and the view keeps it in view") {
  Screen screen;
  screen.settle();
  screen.clickAt(OVER_ROWS_X, rowY(27U));  // the last whole row
  screen.press(ImGuiKey_DownArrow);
  const TableResult result = screen.press(ImGuiKey_DownArrow);
  REQUIRE(selected(result).cursor == 29U);
  REQUIRE(result.visible.first + result.visible.count > 29U);
  REQUIRE(result.visible.first > 0U);
}

TEST_CASE("The command key copies the selection and goes to the ends") {
  Screen screen;
  screen.settle();
  screen.clickAt(OVER_ROWS_X, rowY(2U));
  screen.hold(ImGuiMod_Shift, true);
  screen.clickAt(OVER_ROWS_X, rowY(5U));
  screen.hold(ImGuiMod_Shift, false);

  screen.hold(ImGuiMod_Ctrl, true);
  screen.press(ImGuiKey_C);
  REQUIRE(screen.copied == std::vector<RowRange>{{2U, 4U}});

  const TableResult bottom = screen.press(ImGuiKey_DownArrow);
  REQUIRE(bottom.visible.first + bottom.visible.count == HUGE_COUNT);
  // The selection stays where it was.
  REQUIRE(selected(bottom).cursor == 5U);
  REQUIRE(screen.press(ImGuiKey_UpArrow).scroll.position.row == 0U);
}

TEST_CASE("A jump brings a far row to the middle") {
  Screen screen;
  screen.settle();
  screen.jumpTo = 40'000'000U;
  const TableResult result = screen.settle();
  REQUIRE(result.visible.first < 40'000'000U);
  REQUIRE(result.visible.first + 20U > 40'000'000U);
}

TEST_CASE("Dragging a column's edge changes its width") {
  Screen screen;
  screen.settle();
  // The first column starts after a gap, and its edge is in the next gap.
  const float edge = SPACING_8 + COLUMNS[0].width + SPACING_4;
  ImGui::GetIO().AddMousePosEvent(edge, TABLE_HEADER_HEIGHT / 2.0F);
  screen.settle();
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  screen.settle();
  ImGui::GetIO().AddMousePosEvent(edge + 50.0F, TABLE_HEADER_HEIGHT / 2.0F);
  screen.settle();
  REQUIRE(screen.columns[0].width == Catch::Approx(COLUMNS[0].width + 50.0F));

  ImGui::GetIO().AddMousePosEvent(0.0F, TABLE_HEADER_HEIGHT / 2.0F);
  screen.settle();
  // Never narrower than can be grabbed again.
  REQUIRE(screen.columns[0].width == 16.0F);
}

TEST_CASE("Dragging the thumb to the bottom reaches the last row") {
  Screen screen;
  screen.settle();
  ImGui::GetIO().AddMousePosEvent(OVER_BAR_X, TABLE_HEADER_HEIGHT + 5.0F);
  screen.settle();
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  screen.settle();
  ImGui::GetIO().AddMousePosEvent(OVER_BAR_X, HEIGHT + 200.0F);
  const TableResult bottom = screen.settle();

  REQUIRE(bottom.visible.first + bottom.visible.count == HUGE_COUNT);
  REQUIRE(bottom.scroll.following);

  // Rows that come while following stay in view.
  screen.rows.setCount(HUGE_COUNT + 1000U);
  const TableResult more = screen.settle();
  REQUIRE(more.visible.first + more.visible.count == HUGE_COUNT + 1000U);
}

TEST_CASE("A click on a row stops following") {
  Screen screen;
  screen.rows.setCount(1000U);
  screen.settle();
  // The first click is to give the table the keys.
  screen.clickAt(OVER_ROWS_X, 300.0F);
  const TableResult followed = screen.press(ImGuiKey_End);
  REQUIRE(followed.scroll.following);

  const TableResult clicked = screen.clickAt(OVER_ROWS_X, 200.0F);
  REQUIRE(!clicked.scroll.following);
  // The click moved nothing, and rows that come now do not either.
  REQUIRE(clicked.scroll.position.row == followed.scroll.position.row);
  screen.rows.setCount(2000U);
  REQUIRE(screen.settle().scroll.position.row == followed.scroll.position.row);
}

TEST_CASE("A click below the last row leaves following as it is") {
  Screen screen;
  screen.rows.setCount(1000U);
  screen.settle();
  screen.clickAt(OVER_ROWS_X, 300.0F);
  REQUIRE(screen.press(ImGuiKey_End).scroll.following);
  screen.rows.setCount(5U);
  REQUIRE(screen.clickAt(OVER_ROWS_X, 500.0F).scroll.following);
}

TEST_CASE("The scrollbar keeps its range while dragged") {
  Screen screen;
  screen.rows.setCount(1000U);
  screen.settle();
  const double middle = TABLE_HEADER_HEIGHT + (HEIGHT - 24.0) / 2.0;
  ImGui::GetIO().AddMousePosEvent(OVER_BAR_X, static_cast<float>(middle));
  screen.settle();
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  const uint64_t before = screen.settle().scroll.position.row;
  // Pressing the track brought the thumb's middle there: halfway down.
  REQUIRE(static_cast<double>(before) ==
          Catch::Approx((1000.0 - ROWS_IN_VIEW) / 2.0).margin(2.0));

  screen.rows.setCount(100'000U);
  REQUIRE(screen.settle().scroll.position.row == before);
}

TEST_CASE("A click says which row, also one selected already") {
  Screen screen;
  screen.settle();
  const auto row =
      static_cast<uint64_t>((300.0F - TABLE_HEADER_HEIGHT) / ROW_HEIGHT);
  screen.clickAt(OVER_ROWS_X, 300.0F);
  REQUIRE(screen.pressed == std::optional<uint64_t>(row));
  // Said once, and not for a key.
  screen.pressed.reset();
  screen.press(ImGuiKey_DownArrow);
  REQUIRE(!screen.pressed.has_value());
  screen.clickAt(OVER_ROWS_X, 300.0F);
  REQUIRE(screen.pressed == std::optional<uint64_t>(row));
}

// A color as the draw list has it.
uint32_t packedOf(const Rgb i_color) {
  return IM_COL32((i_color >> 16U) & 0xffU, (i_color >> 8U) & 0xffU,
                  i_color & 0xffU, 255U);
}

RowStyle lookStyle(const UserLook& i_look) {
  RowStyle style;
  style.look = i_look;
  return style;
}

RowStyle markStyle(const MarkColor i_mark) {
  RowStyle style;
  style.mark = i_mark;
  return style;
}

uint32_t tokenOf(const ColorToken i_token) {
  return Theme::packed(Theme::color(THEME_ID_GRAPHITE_DARK, i_token));
}

TEST_CASE("A row in a Text look has every column in its color, a mark not") {
  Screen screen;
  const UserColor color{USER_HUE_BLUE, USER_SHADE_LIGHTER};
  screen.rows.setStyle(lookStyle(UserLook{color}));
  screen.settle();
  REQUIRE(screen.drawn.contains(packedOf(UserPalette::rgb(color))));
  // The line column is secondary. A level mark leaves it dim, a look does not.
  const size_t dimWithLook = screen.drawn[tokenOf(COLOR_TOKEN_DIM)];
  screen.rows.setStyle(markStyle(MARK_COLOR_RED));
  screen.settle();
  REQUIRE(screen.drawn.contains(
      Theme::packed(Theme::mark(THEME_ID_GRAPHITE_DARK, MARK_COLOR_RED))));
  REQUIRE(screen.drawn[tokenOf(COLOR_TOKEN_DIM)] > dimWithLook);
}

TEST_CASE("A row in a Highlight look is filled, its text in the ink") {
  Screen screen;
  const UserColor color{USER_HUE_YELLOW, USER_SHADE_TRUE};
  screen.rows.setStyle(lookStyle(UserLook{color, USER_COLOR_STYLE_HIGHLIGHT}));
  screen.settle();
  REQUIRE(screen.drawn.contains(packedOf(UserPalette::rgb(color))));
  REQUIRE(screen.drawn.contains(packedOf(UserPalette::ink(color))));
  REQUIRE_FALSE(screen.drawn.contains(tokenOf(COLOR_TOKEN_TEXT)));
}

TEST_CASE("A selected row in Highlight keeps its fill, with a frame") {
  Screen screen;
  const UserColor color{USER_HUE_GREEN, USER_SHADE_DARKER};
  screen.rows.setStyle(lookStyle(UserLook{color, USER_COLOR_STYLE_HIGHLIGHT}));
  screen.clickAt(OVER_ROWS_X, TABLE_HEADER_HEIGHT + ROW_HEIGHT * 2.5F);
  REQUIRE(screen.drawn.contains(packedOf(UserPalette::rgb(color))));
  REQUIRE(screen.drawn.contains(tokenOf(COLOR_TOKEN_FOCUS)));
  REQUIRE_FALSE(screen.drawn.contains(tokenOf(COLOR_TOKEN_SELECTED)));

  // In a Text look the selection is filled, as always.
  screen.rows.setStyle(lookStyle(UserLook{color}));
  screen.settle();
  REQUIRE(screen.drawn.contains(tokenOf(COLOR_TOKEN_SELECTED)));
}

TEST_CASE("A paint colors its text, over the colors of the row") {
  constexpr UserColor cyan{USER_HUE_CYAN, USER_SHADE_TRUE};
  constexpr UserColor orange{USER_HUE_ORANGE, USER_SHADE_TRUE};
  Screen screen;
  screen.settle();
  const uint32_t first = IM_COL32((UserPalette::rgb(cyan) >> 16U) & 0xFFU,
                                  (UserPalette::rgb(cyan) >> 8U) & 0xFFU,
                                  UserPalette::rgb(cyan) & 0xFFU, 0xFF);
  const uint32_t second = IM_COL32((UserPalette::rgb(orange) >> 16U) & 0xFFU,
                                   (UserPalette::rgb(orange) >> 8U) & 0xFFU,
                                   UserPalette::rgb(orange) & 0xFFU, 0xFF);
  REQUIRE_FALSE(screen.drawn.contains(first));

  screen.rows.setPaints({{{0U, 2U}, {cyan}}});
  screen.settle();
  CHECK(screen.drawn.contains(first));

  // A later paint over all of it leaves nothing of the first.
  screen.rows.setPaints(
      {{{0U, 2U}, {cyan}}, {{0U, 4U}, {orange, USER_COLOR_STYLE_HIGHLIGHT}}});
  screen.settle();
  CHECK_FALSE(screen.drawn.contains(first));
  CHECK(screen.drawn.contains(second));
}

}  // namespace
}  // namespace iv::ui
