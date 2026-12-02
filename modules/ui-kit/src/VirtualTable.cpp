#include "iv/ui/VirtualTable.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>

#include "iv/ui/TableScroll.h"
#include "iv/ui/Theme.h"

namespace iv::ui {
namespace {

// The widths of the placeholder bars, as parts of the column, so that they do
// not look like a table of their own.
constexpr std::array<float, 5> PLACEHOLDER_PARTS = {0.62F, 0.45F, 0.74F, 0.38F,
                                                    0.55F};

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

Layout layout(const ImVec2& i_at, const ImVec2& i_size) {
  const float right = i_at.x + i_size.x - SCROLLBAR_WIDTH;
  const float top = i_at.y + TABLE_HEADER_HEIGHT;
  const float bottom = i_at.y + i_size.y;
  return {{i_at, ImVec2(i_at.x + i_size.x, top)},
          {ImVec2(i_at.x, top), ImVec2(right, bottom)},
          {ImVec2(right, top), ImVec2(i_at.x + i_size.x, bottom)}};
}

uint32_t packed(const Look& i_look, const ColorToken i_token) {
  return Theme::packed(Theme::color(i_look.mode, i_token));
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

ScrollState keys(const ScrollState& i_state, const TableExtent& i_extent) {
  const double page = std::max(1.0, std::floor(i_extent.visibleRows) - 1.0);
  ScrollState state = i_state;
  if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) {
    state = TableScroll::move(state, -1.0, i_extent);
  }
  if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
    state = TableScroll::move(state, 1.0, i_extent);
  }
  if (ImGui::IsKeyPressed(ImGuiKey_PageUp)) {
    state = TableScroll::move(state, -page, i_extent);
  }
  if (ImGui::IsKeyPressed(ImGuiKey_PageDown)) {
    state = TableScroll::move(state, page, i_extent);
  }
  if (ImGui::IsKeyPressed(ImGuiKey_Home)) {
    state = TableScroll::moveTo(state, {}, i_extent);
  }
  if (ImGui::IsKeyPressed(ImGuiKey_End)) {
    state = TableScroll::moveTo(state, TableScroll::end(i_extent), i_extent);
  }
  return state;
}

// The wheel over the rows, and the keys once the table has been clicked.
ScrollState bodyInput(const ScrollState& i_state, const Area& i_body,
                      const TableExtent& i_extent, TableMemory& o_memory) {
  ScrollState state = i_state;
  if (hitArea("body", i_body) && ImGui::IsItemHovered()) {
    const float wheel = ImGui::GetIO().MouseWheel;
    if (wheel != 0.0F) {
      state = TableScroll::move(
          state, TableWheel::rows({wheel, ImGui::GetTime()}, o_memory.wheel),
          i_extent);
    }
  }
  return ImGui::IsWindowFocused() ? keys(state, i_extent) : state;
}

// Dragging the thumb, or pressing the track to bring the thumb there.
ScrollState scrollbarInput(const ScrollState& i_state, const Area& i_bar,
                           const TableExtent& i_extent, TableMemory& o_memory) {
  if (!hitArea("scrollbar", i_bar) || !ImGui::IsItemActive()) {
    o_memory.drag.reset();
    return i_state;
  }
  const ScrollTrack track{i_bar.max.y - i_bar.min.y, SCROLLBAR_MIN_THUMB};
  const double mouse = ImGui::GetIO().MousePos.y - i_bar.min.y;
  if (ImGui::IsItemActivated()) {
    const auto thumb = TableScroll::thumb(i_state.position, i_extent, track);
    if (!thumb) {
      return i_state;
    }
    const bool onThumb =
        mouse >= thumb->top && mouse < thumb->top + thumb->height;
    o_memory.drag =
        TableDrag{onThumb ? mouse - thumb->top : thumb->height / 2.0, i_extent};
  }
  if (!o_memory.drag) {
    return i_state;
  }
  const TableDrag& drag = *o_memory.drag;
  const auto thumb = TableScroll::thumb({}, drag.extent, track);
  if (!thumb) {
    return i_state;
  }
  const double top = mouse - drag.grab;
  // Dragged to the bottom means the newest row, also if more have come since.
  const ScrollPosition position =
      top >= track.length - thumb->height
          ? TableScroll::end(i_extent)
          : TableScroll::atThumb(top, drag.extent, track);
  return TableScroll::moveTo(i_state, position, i_extent);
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

// One line of text in an area, cut off at its sides.
void text(const FontRef& i_font, const Area& i_area, const uint32_t i_color,
          const std::string_view i_text, const TextAlign i_align) {
  // Dear ImGui takes the text from its start to just past its end.
  const char* const begin = std::to_address(i_text.begin());
  const char* const end = std::to_address(i_text.end());
  float x = i_area.min.x;
  if (i_align == TEXT_ALIGN_RIGHT) {
    const float width =
        i_font.font->CalcTextSizeA(i_font.size, FLT_MAX, 0.0F, begin, end).x;
    x = std::max(i_area.min.x, i_area.max.x - width);
  }
  const float y =
      i_area.min.y + (i_area.max.y - i_area.min.y - i_font.size) / 2.0F;
  // Clipped as it is made, which costs no further draw call.
  const ImVec4 clip(i_area.min.x, i_area.min.y, i_area.max.x, i_area.max.y);
  ImGui::GetWindowDrawList()->AddText(i_font.font, i_font.size, ImVec2(x, y),
                                      i_color, begin, end, 0.0F, &clip);
}

void header(const std::span<const TableColumn> i_columns, const Area& i_header,
            const float i_rowsRight, const Look& i_look) {
  fill(i_header, packed(i_look, COLOR_TOKEN_BAR));
  const Area titles{i_header.min, ImVec2(i_rowsRight, i_header.max.y)};
  forColumns(i_columns, titles,
             [&i_look](const uint32_t, const TableColumn& i_column,
                       const Area& i_area) {
               text(i_look.fonts.header, i_area,
                    packed(i_look, COLOR_TOKEN_DIM), i_column.title,
                    i_column.align);
             });
  fill({ImVec2(i_header.min.x, i_header.max.y - 1.0F), i_header.max},
       packed(i_look, COLOR_TOKEN_LINE));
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
  const bool secondary =
      i_column.secondary && !(i_style.mark && i_style.wholeRow);
  if (secondary) {
    return packed(i_look, COLOR_TOKEN_DIM);
  }
  if (i_style.mark) {
    return Theme::packed(Theme::mark(i_look.mode, *i_style.mark));
  }
  return packed(i_look, i_style.dim ? COLOR_TOKEN_DIM : COLOR_TOKEN_TEXT);
}

void rows(const std::span<const TableColumn> i_columns, const Area& i_body,
          const ScrollPosition& i_position, const RowRange& i_visible,
          const TableSource& i_source, const Look& i_look) {
  ImGui::PushClipRect(i_body.min, i_body.max, true);
  const float first =
      i_body.min.y - static_cast<float>(i_position.offset) * ROW_HEIGHT;
  for (uint64_t i = 0U; i < i_visible.count; ++i) {
    const uint64_t index = i_visible.first + i;
    const float top = first + static_cast<float>(i) * ROW_HEIGHT;
    const Area row{ImVec2(i_body.min.x, top),
                   ImVec2(i_body.max.x, top + ROW_HEIGHT)};
    const std::optional<RowStyle> style = i_source.style(index);
    if (!style) {
      placeholder(i_columns, row, index, i_look);
      continue;
    }
    forColumns(i_columns, row,
               [&](const uint32_t i_column, const TableColumn& i_spec,
                   const Area& i_area) {
                 text(i_spec.strong ? i_look.fonts.logStrong : i_look.fonts.log,
                      i_area, textColor(i_look, *style, i_spec),
                      i_source.cell({index, i_column}).text, i_spec.align);
               });
  }
  ImGui::PopClipRect();
}

void scrollbar(const Area& i_bar, const ScrollPosition& i_position,
               const TableExtent& i_extent, const bool i_dragged,
               const Look& i_look) {
  fill(i_bar, packed(i_look, COLOR_TOKEN_PANEL));
  const ScrollTrack track{i_bar.max.y - i_bar.min.y, SCROLLBAR_MIN_THUMB};
  const auto thumb = TableScroll::thumb(i_position, i_extent, track);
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
      CORNER_RADIUS);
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

  ScrollState state = TableScroll::settle(i_spec.scroll, extent);
  state = bodyInput(state, parts.body, extent, o_memory);
  state = scrollbarInput(state, parts.scrollbar, extent, o_memory);
  const RowRange visible = TableScroll::visible(state.position, extent);

  if (!i_spec.columns.empty()) {
    header(i_spec.columns, parts.header, parts.body.max.x, i_look);
    rows(i_spec.columns, parts.body, state.position, visible, i_source, i_look);
  }
  scrollbar(parts.scrollbar, state.position,
            o_memory.drag ? o_memory.drag->extent : extent,
            o_memory.drag.has_value(), i_look);
  ImGui::EndChild();
  return {state, visible};
}

}  // namespace iv::ui
