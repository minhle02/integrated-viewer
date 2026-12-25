#include "iv/integrated/ui/LayoutPicker.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <string_view>

#include "iv/ui/Icons.h"
#include "iv/ui/Text.h"
#include "iv/ui/Theme.h"

namespace iv::integrated {
namespace {

// A card: the picture of the grid, then the name with a check before it.
constexpr size_t CARDS_IN_ROW = 2U;
constexpr float CARD_NARROWEST = 180.0F;  // wider if a name needs more
constexpr float CARD_PADDING = 8.0F;
constexpr float CARD_GAP = 10.0F;
constexpr float CARD_CORNER = 6.0F;
constexpr float PICTURE_HEIGHT = 78.0F;
constexpr float PICTURE_GAP = 7.0F;  // between the picture and the name
constexpr float NAME_HEIGHT = 16.0F;
constexpr float NAME_SIZE = 12.0F;
constexpr float CHECK_WIDTH = 14.0F;
constexpr float CHECK_GAP = 6.0F;
// The picture: the lower left has the share of the width that the page gives
// it at first.
constexpr float LOWER_LEFT_SHARE = 0.46F;
constexpr float CELL_GAP = 3.0F;
constexpr float CELL_CORNER = 3.0F;
constexpr float CELL_ICON = 12.0F;
constexpr float CELL_ICON_GAP = 4.0F;

struct WidgetLabel {
  const char* icon;
  std::string_view name;
};

// In the order of Widget.
constexpr std::array<WidgetLabel, WIDGET_MAX> LABELS{{
    {ui::ICON_MONITOR, "Mirror"},
    {ui::ICON_SQUARE_TERMINAL, "Terminal"},
    {ui::ICON_SCROLL_TEXT, "Logcat"},
    {ui::ICON_MONITOR, "Mirror 2"},
}};

// The first mirror is "Mirror 1" in a layout that has the second.
std::string_view nameOf(const LayoutGrid& i_grid, const Widget i_widget) {
  const bool two = i_grid.top == WIDGET_SCRCPY_2 ||
                   i_grid.lowerLeft == WIDGET_SCRCPY_2 ||
                   i_grid.lowerRight == WIDGET_SCRCPY_2;
  if (i_widget == WIDGET_SCRCPY && two) {
    return "Mirror 1";
  }
  return LABELS.at(i_widget).name;
}

uint32_t packed(const ui::Look& i_look, const ui::ColorToken i_token) {
  return ui::Theme::packed(ui::Theme::color(i_look.theme, i_token));
}

float widthOf(ImFont& o_font, const float i_size,
              const std::string_view i_text) {
  return o_font
      .CalcTextSizeA(i_size, FLT_MAX, 0.0F, i_text.data(),
                     i_text.data() + i_text.size())
      .x;
}

// One block of the picture: the icon and the name of the widget, in the
// middle. A block too narrow for both shows the name only.
void cell(ImDrawList& o_paint, const ImVec2 i_from, const ImVec2 i_to,
          const LayoutGrid& i_grid, const Widget i_widget,
          const ui::Look& i_look) {
  o_paint.AddRectFilled(i_from, i_to, packed(i_look, ui::COLOR_TOKEN_RAISED),
                        CELL_CORNER);
  o_paint.AddRect(i_from, i_to, packed(i_look, ui::COLOR_TOKEN_STRONG),
                  CELL_CORNER);
  if (i_widget >= WIDGET_MAX) {
    return;
  }
  const WidgetLabel& label = LABELS.at(i_widget);
  const std::string_view text = nameOf(i_grid, i_widget);
  ImFont& iconFont = *i_look.fonts.text.font;
  ImFont& nameFont = *i_look.fonts.header.font;
  const float nameSize = i_look.fonts.header.size;
  const float name = widthOf(nameFont, nameSize, text);
  float icon = widthOf(iconFont, CELL_ICON, label.icon) + CELL_ICON_GAP;
  if (icon + name > i_to.x - i_from.x - 2.0F * CELL_GAP) {
    icon = 0.0F;
  }
  const float left = std::floor((i_from.x + i_to.x - icon - name) / 2.0F);
  const float middle = (i_from.y + i_to.y) / 2.0F;
  if (icon > 0.0F) {
    o_paint.AddText(&iconFont, CELL_ICON,
                    ImVec2(left, std::floor(middle - CELL_ICON / 2.0F)),
                    packed(i_look, ui::COLOR_TOKEN_DIM), label.icon);
  }
  o_paint.AddText(&nameFont, nameSize,
                  ImVec2(left + icon, std::floor(middle - nameSize / 2.0F)),
                  packed(i_look, ui::COLOR_TOKEN_TEXT), text.data(),
                  text.data() + text.size());
}

// One card, at the cursor. True when it was clicked.
bool card(const LayoutGrid& i_grid, const bool i_now, const float i_width,
          const ui::Look& i_look) {
  const float height =
      CARD_PADDING + PICTURE_HEIGHT + PICTURE_GAP + NAME_HEIGHT + CARD_PADDING;
  const bool clicked = ImGui::InvisibleButton("card", ImVec2(i_width, height));
  if (ImGui::IsItemHovered()) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  }
  const ImVec2 from = ImGui::GetItemRectMin();
  const ImVec2 to = ImGui::GetItemRectMax();
  ImDrawList& paint = *ImGui::GetWindowDrawList();
  paint.AddRectFilled(
      from, to,
      packed(i_look, i_now ? ui::COLOR_TOKEN_SELECTED : ui::COLOR_TOKEN_PANEL),
      CARD_CORNER);
  paint.AddRect(
      from, to,
      packed(i_look, i_now ? ui::COLOR_TOKEN_FOCUS : ui::COLOR_TOKEN_LINE),
      CARD_CORNER);

  // The picture: one block across the top, and one or two under it.
  const float left = from.x + CARD_PADDING;
  const float right = to.x - CARD_PADDING;
  const float top = from.y + CARD_PADDING;
  const float rowHeight = (PICTURE_HEIGHT - CELL_GAP) / 2.0F;
  const float lower = top + rowHeight + CELL_GAP;
  const float split =
      std::floor(left + (right - left - CELL_GAP) * LOWER_LEFT_SHARE);
  cell(paint, ImVec2(left, top), ImVec2(right, top + rowHeight), i_grid,
       i_grid.top, i_look);
  if (i_grid.lowerRight) {
    cell(paint, ImVec2(left, lower), ImVec2(split, lower + rowHeight), i_grid,
         i_grid.lowerLeft, i_look);
    cell(paint, ImVec2(split + CELL_GAP, lower),
         ImVec2(right, lower + rowHeight), i_grid, *i_grid.lowerRight, i_look);
  } else {
    cell(paint, ImVec2(left, lower), ImVec2(right, lower + rowHeight), i_grid,
         i_grid.lowerLeft, i_look);
  }

  // The name, with a check if it is the layout now.
  ImFont& font = *i_look.fonts.text.font;
  const float nameTop = top + PICTURE_HEIGHT + PICTURE_GAP +
                        std::floor((NAME_HEIGHT - NAME_SIZE) / 2.0F);
  if (i_now) {
    paint.AddText(&font, NAME_SIZE, ImVec2(left, nameTop),
                  packed(i_look, ui::COLOR_TOKEN_FOCUS), ui::ICON_CHECK);
  }
  paint.AddText(&font, NAME_SIZE,
                ImVec2(left + CHECK_WIDTH + CHECK_GAP, nameTop),
                packed(i_look, ui::COLOR_TOKEN_TEXT), i_grid.name.data(),
                i_grid.name.data() + i_grid.name.size());
  return clicked;
}

}  // namespace

bool LayoutPicker::draw(const Layout i_layout, const ui::Look& i_look,
                        const mvu::Dispatch<IntegratedMsg>& i_dispatch) {
  ui::Text::draw({.text = "Integrated layout", .kind = ui::TEXT_KIND_HEADER},
                 i_look);
  ImGui::Dummy(ImVec2(0.0F, ui::SPACING_4));
  // All cards are as wide as the widest name needs.
  float width = CARD_NARROWEST;
  for (const LayoutGrid& grid : LAYOUTS) {
    width = std::max(width, std::ceil(CARD_PADDING + CHECK_WIDTH + CHECK_GAP +
                                      widthOf(*i_look.fonts.text.font,
                                              NAME_SIZE, grid.name) +
                                      CARD_PADDING));
  }
  bool picked = false;
  for (size_t index = 0U; index < LAYOUTS.size(); ++index) {
    // Two cards in a row, with a gap between the rows as between the cards.
    if (index % CARDS_IN_ROW != 0U) {
      ImGui::SameLine(0.0F, CARD_GAP);
    } else if (index > 0U) {
      ImGui::SetCursorPosY(ImGui::GetCursorPosY() -
                           ImGui::GetStyle().ItemSpacing.y + CARD_GAP);
    }
    ImGui::PushID(static_cast<int>(index));
    if (card(LAYOUTS.at(index), index == i_layout, width, i_look)) {
      i_dispatch.send(LayoutPicked{static_cast<Layout>(index)});
      picked = true;
    }
    ImGui::PopID();
  }
  return picked;
}

}  // namespace iv::integrated
