#include "iv/ui/VirtualTable.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string_view>

#include "CellLine.h"
#include "Draw.h"
#include "RowWraps.h"
#include "iv/ui/RowHeights.h"
#include "iv/ui/TableScroll.h"
#include "iv/ui/TableSelect.h"
#include "iv/ui/TextCut.h"
#include "iv/ui/TextPieces.h"
#include "iv/ui/Theme.h"

namespace iv::ui {
namespace {

// The widths of the placeholder bars, as parts of the column, so that they do
// not look like a table of their own.
constexpr std::array<float, 5> PLACEHOLDER_PARTS = {0.62F, 0.45F, 0.74F, 0.38F,
                                                    0.55F};
constexpr float NARROWEST_COLUMN = 16.0F;
// Scrolling while dragging outside the rows, in rows a second: this much at
// once, this much more for each unit of distance, and never more than the last.
constexpr double DRAG_SPEED = 10.0;
constexpr double DRAG_SPEED_PER_UNIT = 2.0;
constexpr double DRAG_SPEED_MOST = 1000.0;
// A frame longer than this, such as after the window sat idle, counts as this.
constexpr double LONGEST_FRAME = 0.1;
// The frame of a selected row that is highlighted.
constexpr float SELECTED_FRAME = 2.0F;
// A column with less room than this text does not wrap.
constexpr std::string_view LEAST_WRAPPED = "00";

struct Area {
  ImVec2 min;
  ImVec2 max;
};

// Where the parts of a table are.
struct Layout {
  Area header;
  Area body;
  Area scrollbar;
};

// What one line of text is drawn with.
Layout layout(const ImVec2& i_at, const ImVec2& i_size) {
  const float right = i_at.x + i_size.x - SCROLLBAR_WIDTH;
  const float top = i_at.y + TABLE_HEADER_HEIGHT;
  const float bottom = i_at.y + i_size.y;
  return {{i_at, ImVec2(i_at.x + i_size.x, top)},
          {ImVec2(i_at.x, top), ImVec2(right, bottom)},
          {ImVec2(right, top), ImVec2(i_at.x + i_size.x, bottom)}};
}

uint32_t packed(const Look& i_look, const ColorToken i_token) {
  return Theme::packed(Theme::color(i_look.theme, i_token));
}

void fill(const Area& i_area, const uint32_t i_color) {
  ImGui::GetWindowDrawList()->AddRectFilled(i_area.min, i_area.max, i_color);
}

// Makes the area take the mouse. False for one too small to be an item.
bool hitArea(const char* const i_id, const Area& i_area) {
  const ImVec2 size(i_area.max.x - i_area.min.x, i_area.max.y - i_area.min.y);
  if (size.x < 1.0F || size.y < 1.0F) {
    return false;
  }
  ImGui::SetCursorScreenPos(i_area.min);
  ImGui::InvisibleButton(i_id, size);
  return true;
}

// The arrows move the selection, which the view follows, or scroll the view
// when nothing is selected.
void arrow(const SelectStep i_step, const TableExtent& i_extent,
           const RowHeights& i_heights, TableResult& o_result) {
  if (!o_result.selection) {
    o_result.scroll = TableScroll::move(o_result.scroll,
                                        i_step == SELECT_STEP_UP ? -1.0 : 1.0,
                                        i_extent, i_heights);
    return;
  }
  o_result.selection = TableSelect::step(o_result.selection, i_step,
                                         ImGui::GetIO().KeyShift, i_extent);
  if (o_result.selection) {
    o_result.scroll = TableScroll::reveal(
        o_result.scroll, o_result.selection->cursor, i_extent, i_heights);
  }
}

void keys(const TableExtent& i_extent, const RowHeights& i_heights,
          TableResult& o_result) {
  const double page = std::max(1.0, std::floor(i_extent.visibleRows) - 1.0);
  ScrollState& scroll = o_result.scroll;
  // On macOS Dear ImGui reports ⌘ as Ctrl.
  const bool command = ImGui::GetIO().KeyCtrl;
  const bool up = ImGui::IsKeyPressed(ImGuiKey_UpArrow);
  const bool down = ImGui::IsKeyPressed(ImGuiKey_DownArrow);
  const bool home = ImGui::IsKeyPressed(ImGuiKey_Home) || (command && up);
  const bool end = ImGui::IsKeyPressed(ImGuiKey_End) || (command && down);

  if (command && ImGui::IsKeyPressed(ImGuiKey_C, false) && o_result.selection) {
    o_result.copy = TableSelect::ranges(*o_result.selection);
  }
  if (!command && up) {
    arrow(SELECT_STEP_UP, i_extent, i_heights, o_result);
  }
  if (!command && down) {
    arrow(SELECT_STEP_DOWN, i_extent, i_heights, o_result);
  }
  if (ImGui::IsKeyPressed(ImGuiKey_PageUp)) {
    scroll = TableScroll::move(scroll, -page, i_extent, i_heights);
  }
  if (ImGui::IsKeyPressed(ImGuiKey_PageDown)) {
    scroll = TableScroll::move(scroll, page, i_extent, i_heights);
  }
  if (home) {
    scroll = TableScroll::moveTo(scroll, {}, i_extent, i_heights);
  }
  if (end) {
    scroll = TableScroll::moveTo(scroll, TableScroll::end(i_extent, i_heights),
                                 i_extent, i_heights);
  }
}

// The number of the row at a height, counted from the top of the rows. The
// number of rows if it is past the last.
uint64_t rowAt(const ScrollPosition& i_top, const double i_height,
               const TableExtent& i_extent, const RowHeights& i_heights) {
  return TableScroll::rowAt(i_top, i_height / ROW_HEIGHT, i_extent, i_heights);
}

// The row under the mouse is selected, or the selection extended to it with
// Shift, or added or taken out with Ctrl (⌘ on macOS). Following stops, so that
// rows do not move away from what was clicked. False where there is no row.
bool click(const Area& i_body, const TableExtent& i_extent,
           const RowHeights& i_heights, TableResult& o_result) {
  const ImGuiIO& io = ImGui::GetIO();
  const uint64_t row = rowAt(o_result.scroll.position,
                             io.MousePos.y - i_body.min.y, i_extent, i_heights);
  if (row >= i_extent.rowCount) {
    return false;
  }
  // On macOS Dear ImGui reports ⌘ as Ctrl.
  if (io.KeyCtrl) {
    o_result.selection =
        TableSelect::toggle(o_result.selection, row, io.KeyShift);
  } else {
    o_result.selection =
        TableSelect::click(o_result.selection, row, io.KeyShift);
  }
  o_result.scroll.following = false;
  if (!io.KeyCtrl && !io.KeyShift) {
    o_result.pressed = row;
  }
  return true;
}

// A right-click on a row asks for a menu. It keeps a selection that has the
// row, and otherwise selects the row alone.
void rightClick(const Area& i_body, const TableExtent& i_extent,
                const RowHeights& i_heights, TableResult& o_result) {
  const uint64_t row =
      rowAt(o_result.scroll.position, ImGui::GetIO().MousePos.y - i_body.min.y,
            i_extent, i_heights);
  if (row >= i_extent.rowCount) {
    return;
  }
  if (!o_result.selection || !TableSelect::contains(*o_result.selection, row)) {
    o_result.selection = TableSelect::click(o_result.selection, row, false);
  }
  o_result.scroll.following = false;
  o_result.menu = true;
}

// Scrolls toward a mouse held above or below the rows. Whether it moved.
bool scrollToward(const Area& i_body, const TableExtent& i_extent,
                  const RowHeights& i_heights, ScrollState& o_scroll) {
  const ImGuiIO& io = ImGui::GetIO();
  // Negative above the rows, positive below them.
  const double outside = std::min(0.0F, io.MousePos.y - i_body.min.y) +
                         std::max(0.0F, io.MousePos.y - i_body.max.y);
  if (outside == 0.0) {
    return false;
  }
  const double speed = std::min(
      DRAG_SPEED_MOST, DRAG_SPEED + std::abs(outside) * DRAG_SPEED_PER_UNIT);
  // Less than a screen in one frame, so that every row passed is shown, and so
  // can be kept by whoever keeps the selected lines.
  const double rows = std::min(
      speed * std::min(static_cast<double>(io.DeltaTime), LONGEST_FRAME),
      std::max(1.0, i_extent.visibleRows - 1.0));
  const ScrollPosition before = o_scroll.position;
  o_scroll = TableScroll::move(o_scroll, outside < 0.0 ? -rows : rows, i_extent,
                               i_heights);
  return o_scroll.position.row != before.row ||
         o_scroll.position.offset != before.offset;
}

// Extends the selection to the row under a mouse dragged from a row.
void drag(const Area& i_body, const TableExtent& i_extent,
          const RowHeights& i_heights, TableResult& o_result) {
  o_result.animating =
      scrollToward(i_body, i_extent, i_heights, o_result.scroll);
  // Scrolling down to the end must not start following, which would move rows
  // away under a selection being made.
  o_result.scroll.following = false;
  const float height = i_body.max.y - i_body.min.y;
  const float mouse = std::clamp(ImGui::GetIO().MousePos.y - i_body.min.y, 0.0F,
                                 std::max(0.0F, height - 1.0F));
  if (i_extent.rowCount > 0U) {
    o_result.selection = TableSelect::dragTo(
        o_result.selection,
        std::min(rowAt(o_result.scroll.position, mouse, i_extent, i_heights),
                 i_extent.rowCount - 1U));
  }
}

// The wheel and the mouse over the rows, and the keys once clicked.
void bodyInput(const Area& i_body, const TableExtent& i_extent,
               const RowHeights& i_heights, TableMemory& o_memory,
               TableResult& o_result) {
  if (hitArea("body", i_body)) {
    const float wheel = ImGui::GetIO().MouseWheel;
    if (wheel != 0.0F && ImGui::IsItemHovered()) {
      o_result.scroll = TableScroll::move(
          o_result.scroll,
          TableWheel::rows({wheel, ImGui::GetTime()}, o_memory.wheel), i_extent,
          i_heights);
    }
    if (ImGui::IsItemActivated()) {
      o_memory.pressedRow = click(i_body, i_extent, i_heights, o_result);
    }
    // On release, so that a right-click elsewhere first closes the menu there
    // is, and then brings up the next.
    if (ImGui::IsItemHovered() &&
        ImGui::IsMouseReleased(ImGuiMouseButton_Right)) {
      rightClick(i_body, i_extent, i_heights, o_result);
    }
    // Only once the mouse has moved: a click held while rows arrive is a click.
    if (ImGui::IsItemActive() && o_memory.pressedRow &&
        ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
      drag(i_body, i_extent, i_heights, o_result);
    }
  }
  if (ImGui::IsWindowFocused()) {
    keys(i_extent, i_heights, o_result);
  }
}

// Dragging the thumb, or pressing the track to bring the thumb there.
ScrollState scrollbarInput(const ScrollState& i_state, const Area& i_bar,
                           const TableExtent& i_extent,
                           const RowHeights& i_heights, TableMemory& o_memory) {
  if (!hitArea("scrollbar", i_bar) || !ImGui::IsItemActive()) {
    o_memory.drag.reset();
    return i_state;
  }
  const ScrollTrack track{i_bar.max.y - i_bar.min.y, SCROLLBAR_MIN_THUMB};
  const double mouse = ImGui::GetIO().MousePos.y - i_bar.min.y;
  if (ImGui::IsItemActivated()) {
    const ScrollPosition end = TableScroll::end(i_extent, i_heights);
    const auto thumb =
        TableScroll::thumb(i_state.position, i_extent, track, end);
    if (!thumb) {
      return i_state;
    }
    const bool onThumb =
        mouse >= thumb->top && mouse < thumb->top + thumb->height;
    o_memory.drag = TableDrag{
        onThumb ? mouse - thumb->top : thumb->height / 2.0, i_extent, end};
  }
  if (!o_memory.drag) {
    return i_state;
  }
  const TableDrag& drag = *o_memory.drag;
  const auto thumb = TableScroll::thumb({}, drag.extent, track, drag.end);
  if (!thumb) {
    return i_state;
  }
  const double top = mouse - drag.grab;
  // Dragged to the bottom means the newest row, also if more have come since.
  const ScrollPosition position =
      top >= track.length - thumb->height
          ? TableScroll::end(i_extent, i_heights)
          : TableScroll::atThumb(top, drag.extent, track, drag.end);
  return TableScroll::moveTo(i_state, position, i_extent, i_heights);
}

bool isSame(const ScrollPosition& i_one, const ScrollPosition& i_other) {
  // A caller need not keep a move that is far less than a pixel.
  constexpr double STILL = 1e-3;
  return i_one.row == i_other.row &&
         std::abs(i_one.offset - i_other.offset) <= STILL;
}

// Keeps a row that a jump brought into view in its place while the rows above
// it arrive, until all of them are here or the user does something else.
void holdRow(const TableSource& i_source, const TableExtent& i_extent,
             const RowHeights& i_heights, TableMemory& o_memory,
             TableResult& o_result) {
  if (!o_memory.hold) {
    return;
  }
  TableHold& hold = *o_memory.hold;
  // The row goes with new filters, which number the rows anew.
  if (!isSame(hold.position, o_result.scroll.position) ||
      o_result.scroll.following || !i_source.style(hold.row)) {
    o_memory.hold.reset();
    return;
  }
  hold.position = TableScroll::center(hold.row, i_extent, i_heights);
  o_result.scroll.position = hold.position;
  bool allHere = true;
  for (uint64_t row = hold.position.row; row < hold.row && allHere; ++row) {
    allHere = i_source.style(row).has_value();
  }
  if (allHere) {
    o_memory.hold.reset();
  }
}

// Calls i_each with each column and where it is, from the left.
template <class Each>
void forColumns(const std::span<const TableColumn> i_columns, const Area& i_row,
                const Each& i_each) {
  float fixed = 0.0F;
  for (const TableColumn& column : i_columns) {
    fixed += column.width + SPACING_8;
  }
  const float rest = std::max(0.0F, i_row.max.x - i_row.min.x - fixed);
  float x = i_row.min.x + SPACING_8;
  for (uint32_t i = 0U; i < i_columns.size(); ++i) {
    const TableColumn& column = i_columns[i];
    const float width = column.width > 0.0F ? column.width : rest;
    const float right = std::min(x + width, i_row.max.x);
    if (right > x) {
      i_each(i, column,
             Area{ImVec2(x, i_row.min.y), ImVec2(right, i_row.max.y)});
    }
    x += width + SPACING_8;
  }
}

// The titles, and the edges by which the columns of a fixed width are dragged.
void header(const std::span<const TableColumn> i_columns, const Area& i_header,
            const float i_rowsRight, const Look& i_look, TableMemory& o_memory,
            TableResult& o_result) {
  fill(i_header, packed(i_look, COLOR_TOKEN_BAR));
  const Area titles{i_header.min, ImVec2(i_rowsRight, i_header.max.y)};
  std::vector<TextPiece> pieces;
  forColumns(
      i_columns, titles,
      [&](const uint32_t i_index, const TableColumn& i_column,
          const Area& i_area) {
        const CellInk ink{i_look.fonts.header, packed(i_look, COLOR_TOKEN_DIM)};
        CellLine::draw(ink, {i_area.min, i_area.max}, {i_column.title, {}, {}},
                       i_column.align, pieces);
        if (i_column.width <= 0.0F) {
          return;
        }
        // The edge is in the middle of the gap after the column.
        const float edge = i_area.max.x + SPACING_4;
        const Area handle{ImVec2(edge - SPACING_4, i_header.min.y),
                          ImVec2(edge + SPACING_4, i_header.max.y)};
        ImGui::PushID(static_cast<int>(i_index));
        const bool usable = hitArea("column", handle);
        const bool active = usable && ImGui::IsItemActive();
        const bool over = active || (usable && ImGui::IsItemHovered());
        if (usable && ImGui::IsItemActivated()) {
          o_memory.columnDrag =
              ColumnDrag{i_index, i_column.width, ImGui::GetIO().MousePos.x};
        }
        ImGui::PopID();
        const auto& drag = o_memory.columnDrag;
        if (drag && drag->column == i_index) {
          if (active) {
            const float moved = ImGui::GetIO().MousePos.x - drag->mouse;
            o_result.resize = ColumnResize{
                i_index, std::max(NARROWEST_COLUMN, drag->width + moved)};
          } else {
            o_memory.columnDrag.reset();
          }
        }
        if (over) {
          ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        }
        fill({ImVec2(edge, i_header.min.y + SPACING_4),
              ImVec2(edge + 1.0F, i_header.max.y - SPACING_4)},
             packed(i_look, over ? COLOR_TOKEN_FOCUS : COLOR_TOKEN_STRONG));
      });
  fill({ImVec2(i_header.min.x, i_header.max.y - 1.0F), i_header.max},
       packed(i_look, COLOR_TOKEN_LINE));
}

// The column that wraps in a row, and the room it has. One line if there is no
// such column, or no room.
WrapSpec wrapOf(const TableSpec& i_spec, const Area& i_body,
                const Look& i_look) {
  WrapSpec wrap;
  forColumns(i_spec.columns, i_body,
             [&](const uint32_t i_index, const TableColumn& i_column,
                 const Area& i_area) {
               if (!i_column.wraps) {
                 return;
               }
               const FontRef& font =
                   i_column.strong ? i_look.fonts.logStrong : i_look.fonts.log;
               const float width = i_area.max.x - i_area.min.x;
               const bool room = !TextCut::fit(font, LEAST_WRAPPED, width).cut;
               wrap = {i_index, font, width, room ? i_spec.maxLines : 1U};
             });
  return wrap;
}

void placeholder(const std::span<const TableColumn> i_columns,
                 const Area& i_row, const uint64_t i_index,
                 const Look& i_look) {
  const auto last = static_cast<uint32_t>(i_columns.size()) - 1U;
  const float part = PLACEHOLDER_PARTS.at(i_index % PLACEHOLDER_PARTS.size());
  forColumns(
      i_columns, i_row,
      [&](const uint32_t i_column, const TableColumn&, const Area& i_area) {
        if (i_column != last) {
          return;
        }
        const float top =
            i_area.min.y + (ROW_HEIGHT - PLACEHOLDER_HEIGHT) / 2.0F;
        const float right = i_area.min.x + (i_area.max.x - i_area.min.x) * part;
        fill({ImVec2(i_area.min.x, top),
              ImVec2(right, top + PLACEHOLDER_HEIGHT)},
             packed(i_look, COLOR_TOKEN_LINE));
      });
}

uint32_t textColor(const Look& i_look, const RowStyle& i_style,
                   const TableColumn& i_column) {
  // A filter's look takes every column.
  if (i_style.look) {
    return i_style.look->style == USER_COLOR_STYLE_HIGHLIGHT
               ? Draw::userInk(i_style.look->color)
               : Draw::user(i_style.look->color);
  }
  // A faint row is faint in every column, unless a mark takes its place.
  if (i_style.faint && !i_style.mark) {
    return packed(i_look, COLOR_TOKEN_FAINT);
  }
  if (i_column.secondary) {
    return packed(i_look, COLOR_TOKEN_DIM);
  }
  if (i_style.mark) {
    return Theme::packed(Theme::mark(i_look.theme, *i_style.mark));
  }
  return packed(i_look, i_style.dim ? COLOR_TOKEN_DIM : COLOR_TOKEN_TEXT);
}

// Behind the text. A highlighted row keeps its color when it is selected,
// and a frame in the focus color shows the selection, as the selection's
// color under black or white text is not readable.
void rowBackground(const Area& i_row, const std::optional<RowStyle>& i_style,
                   const bool i_selected, const Look& i_look) {
  const bool highlight = i_style && i_style->look &&
                         i_style->look->style == USER_COLOR_STYLE_HIGHLIGHT;
  if (highlight) {
    fill(i_row, Draw::user(i_style->look->color));
    if (i_selected) {
      ImGui::GetWindowDrawList()->AddRect(
          ImVec2(i_row.min.x + 1.0F, i_row.min.y + 1.0F),
          ImVec2(i_row.max.x - 1.0F, i_row.max.y - 1.0F),
          packed(i_look, COLOR_TOKEN_FOCUS), 0.0F, SELECTED_FRAME);
    }
  } else if (i_selected) {
    fill(i_row, packed(i_look, COLOR_TOKEN_SELECTED));
  }
}

// Over the background of a row and under its text: a line on the last pixel of
// the row, and one after each column of a fixed width, below the header's edge.
void rowBorders(const std::span<const TableColumn> i_columns, const Area& i_row,
                const Look& i_look) {
  const uint32_t ink = packed(i_look, COLOR_TOKEN_LINE);
  fill({ImVec2(i_row.min.x, i_row.max.y - 1.0F), i_row.max}, ink);
  forColumns(
      i_columns, i_row,
      [&](const uint32_t, const TableColumn& i_column, const Area& i_area) {
        if (i_column.width > 0.0F) {
          const float edge = i_area.max.x + SPACING_4;
          fill({ImVec2(edge, i_row.min.y), ImVec2(edge + 1.0F, i_row.max.y)},
               ink);
        }
      });
}

void rows(const TableSpec& i_spec, const Area& i_body,
          const TableResult& i_state, const TableSource& i_source,
          const RowWraps& i_wraps, const Look& i_look) {
  const std::span<const TableColumn> columns = i_spec.columns;
  ImGui::PushClipRect(i_body.min, i_body.max, true);
  const ScrollPosition& position = i_state.scroll.position;
  float top = i_body.min.y;
  if (position.offset > 0.0) {
    top -= static_cast<float>(position.offset * i_wraps.of(position.row)) *
           ROW_HEIGHT;
  }
  float next = top;
  std::vector<TextPiece> pieces;
  for (uint64_t i = 0U; i < i_state.visible.count; ++i) {
    const uint64_t index = i_state.visible.first + i;
    top = next;
    next += static_cast<float>(i_wraps.of(index)) * ROW_HEIGHT;
    const Area row{ImVec2(i_body.min.x, top), ImVec2(i_body.max.x, next)};
    // Every column has its text on the first line of the row.
    const Area firstLine{row.min, ImVec2(row.max.x, top + ROW_HEIGHT)};
    const std::optional<RowStyle> style = i_source.style(index);
    const bool selected =
        i_state.selection && TableSelect::contains(*i_state.selection, index);
    rowBackground(row, style, selected, i_look);
    if (i_spec.borders) {
      rowBorders(columns, row, i_look);
    }
    if (!style) {
      placeholder(columns, firstLine, index, i_look);
      continue;
    }
    std::optional<uint32_t> under;
    if (style->look && style->look->style == USER_COLOR_STYLE_HIGHLIGHT) {
      under =
          packed(i_look, selected ? COLOR_TOKEN_SELECTED : COLOR_TOKEN_TABLE);
    }
    forColumns(
        columns, firstLine,
        [&](const uint32_t i_index, const TableColumn& i_column,
            const Area& i_area) {
          const CellInk ink{
              i_column.strong ? i_look.fonts.logStrong : i_look.fonts.log,
              textColor(i_look, *style, i_column),
              packed(i_look, COLOR_TOKEN_HIT),
              packed(i_look, COLOR_TOKEN_HIT_TEXT), under};
          const Rect area{i_area.min, i_area.max};
          if (i_column.wraps && i_wraps.wraps()) {
            const WrappedText text = i_wraps.lines(index);
            CellLine::drawLines(ink, area, i_source.cell({index, i_index}),
                                text.lines, text.cut, ROW_LINE_STEP, pieces);
            return;
          }
          CellLine::draw(ink, area, i_source.cell({index, i_index}),
                         i_column.align, pieces);
        });
  }
  ImGui::PopClipRect();
}

void scrollbar(const Area& i_bar, const ScrollPosition& i_position,
               const TableExtent& i_extent, const ScrollPosition& i_end,
               const bool i_dragged, const Look& i_look) {
  fill(i_bar, packed(i_look, COLOR_TOKEN_PANEL));
  const ScrollTrack track{i_bar.max.y - i_bar.min.y, SCROLLBAR_MIN_THUMB};
  const auto thumb = TableScroll::thumb(i_position, i_extent, track, i_end);
  if (!thumb) {
    return;
  }
  const float top = i_bar.min.y + static_cast<float>(thumb->top);
  const Area area{
      ImVec2(i_bar.min.x + SPACING_2, top),
      ImVec2(i_bar.max.x - SPACING_2, top + static_cast<float>(thumb->height))};
  ImGui::GetWindowDrawList()->AddRectFilled(
      area.min, area.max,
      packed(i_look, i_dragged ? COLOR_TOKEN_FAINT : COLOR_TOKEN_STRONG),
      Theme::palette(i_look.theme).corner);
}

}  // namespace

TableResult VirtualTable::draw(const TableSpec& i_spec,
                               const TableSource& i_source, const Look& i_look,
                               TableMemory& o_memory) {
  // The child window must neither scroll nor pass the wheel on to its parent.
  const auto flags = static_cast<ImGuiWindowFlags>(
      static_cast<uint32_t>(ImGuiWindowFlags_NoScrollbar) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoScrollWithMouse));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
  ImGui::BeginChild(i_spec.id, ImVec2(0.0F, 0.0F), ImGuiChildFlags_None, flags);
  ImGui::PopStyleVar();

  const Layout parts =
      layout(ImGui::GetCursorScreenPos(), ImGui::GetContentRegionAvail());
  const float height = std::max(0.0F, parts.body.max.y - parts.body.min.y);
  const TableExtent extent{i_source.rowCount(), height / ROW_HEIGHT};

  const RowWraps wraps(i_source, wrapOf(i_spec, parts.body, i_look));

  TableResult result;
  result.scroll = TableScroll::settle(i_spec.scroll, extent, wraps);
  result.selection = TableSelect::clamp(i_spec.selection, extent);
  if (i_spec.jumpTo) {
    const ScrollPosition before = result.scroll.position;
    result.scroll =
        TableScroll::jump(result.scroll, *i_spec.jumpTo, extent, wraps);
    o_memory.hold.reset();
    if (wraps.wraps() && !isSame(before, result.scroll.position)) {
      o_memory.hold = TableHold{*i_spec.jumpTo, result.scroll.position};
    }
  }
  const std::optional<TableSelection> selected = result.selection;
  bodyInput(parts.body, extent, wraps, o_memory, result);
  result.scroll =
      scrollbarInput(result.scroll, parts.scrollbar, extent, wraps, o_memory);
  if (result.selection != selected) {
    o_memory.hold.reset();  // a row clicked must not move away
  }
  holdRow(i_source, extent, wraps, o_memory, result);
  result.visible = TableScroll::visible(result.scroll.position, extent, wraps);
  result.fits = static_cast<uint64_t>(std::ceil(extent.visibleRows));

  if (!i_spec.columns.empty()) {
    header(i_spec.columns, parts.header, parts.body.max.x, i_look, o_memory,
           result);
    rows(i_spec, parts.body, result, i_source, wraps, i_look);
  }
  scrollbar(
      parts.scrollbar, result.scroll.position,
      o_memory.drag ? o_memory.drag->extent : extent,
      o_memory.drag ? o_memory.drag->end : TableScroll::end(extent, wraps),
      o_memory.drag.has_value(), i_look);
  ImGui::EndChild();
  return result;
}

}  // namespace iv::ui
