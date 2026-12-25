#include "Draw.h"

#include <algorithm>
#include <cfloat>
#include <cstdint>
#include <memory>

#include "iv/ui/Icons.h"
#include "iv/ui/TextCut.h"
#include "iv/ui/Theme.h"
#include "iv/ui/UserPalette.h"

namespace iv::ui {
namespace {

uint32_t packedRgb(const Rgb i_color) {
  return IM_COL32((i_color >> 16U) & 0xffU, (i_color >> 8U) & 0xffU,
                  i_color & 0xffU, 255U);
}

// How far slanted text leans: the tangent of about 10 degrees, as Inter Italic.
constexpr float SLANT = 0.18F;

}  // namespace

uint32_t Draw::color(const Look& i_look, const ColorToken i_token) {
  return Theme::packed(Theme::color(i_look.theme, i_token));
}

uint32_t Draw::mark(const Look& i_look, const MarkColor i_mark) {
  return Theme::packed(Theme::mark(i_look.theme, i_mark));
}

uint32_t Draw::user(const UserColor i_color) {
  return packedRgb(UserPalette::rgb(i_color));
}

uint32_t Draw::userInk(const UserColor i_color) {
  return packedRgb(UserPalette::ink(i_color));
}

float Draw::corner(const Look& i_look) {
  return Theme::palette(i_look.theme).corner;
}

float Draw::popupCorner(const Look& i_look) {
  return Theme::palette(i_look.theme).popupCorner;
}

void Draw::fill(const Rect& i_area, const uint32_t i_color,
                const float i_rounding) {
  ImGui::GetWindowDrawList()->AddRectFilled(i_area.min, i_area.max, i_color,
                                            i_rounding);
}

void Draw::border(const Rect& i_area, const uint32_t i_color,
                  const float i_rounding, const float i_thickness) {
  ImGui::GetWindowDrawList()->AddRect(i_area.min, i_area.max, i_color,
                                      i_rounding, i_thickness);
}

float Draw::width(const FontRef& i_font, const std::string_view i_text) {
  if (i_text.empty()) {
    return 0.0F;
  }
  return i_font.font
      ->CalcTextSizeA(i_font.size, FLT_MAX, 0.0F,
                      std::to_address(i_text.begin()),
                      std::to_address(i_text.end()))
      .x;
}

void Draw::text(const Rect& i_area, const Label& i_label) {
  const float room = i_area.max.x - i_area.min.x;
  const CutText cut = TextCut::fit(i_label.font, i_label.text, room);
  const std::string_view shown = i_label.text.substr(0U, cut.length);
  float x = i_area.min.x;
  if (i_label.align == TEXT_ALIGN_RIGHT) {
    const float all =
        cut.width + (cut.cut ? width(i_label.font, TextCut::DOTS) : 0.0F);
    x = std::max(i_area.min.x, i_area.max.x - all);
  }
  const float y =
      i_area.min.y + (i_area.max.y - i_area.min.y - i_label.font.size) / 2.0F;
  const ImVec4 clip(i_area.min.x, i_area.min.y, i_area.max.x, i_area.max.y);
  ImDrawList& list = *ImGui::GetWindowDrawList();
  const int32_t firstVertex = list.VtxBuffer.Size;
  const auto add = [&](const float i_x, const std::string_view i_piece) {
    if (!i_piece.empty()) {
      list.AddText(i_label.font.font, i_label.font.size, ImVec2(i_x, y),
                   i_label.color, std::to_address(i_piece.begin()),
                   std::to_address(i_piece.end()), 0.0F, &clip);
    }
  };
  add(x, shown);
  if (cut.cut) {
    add(x + cut.width, TextCut::DOTS);
  }
  if (i_label.slanted) {
    // About the middle of the line, so the letters stay where they were.
    const float middle = y + i_label.font.size / 2.0F;
    for (int32_t index = firstVertex; index < list.VtxBuffer.Size; ++index) {
      ImDrawVert& vertex = list.VtxBuffer[index];
      vertex.pos.x += (middle - vertex.pos.y) * SLANT;
    }
  }
}

Press Draw::press(const char* const i_id, const ImVec2& i_size) {
  Press press;
  press.area.min = ImGui::GetCursorScreenPos();
  press.area.max = ImVec2(press.area.min.x + std::max(1.0F, i_size.x),
                          press.area.min.y + std::max(1.0F, i_size.y));
  press.clicked = ImGui::InvisibleButton(
      i_id, ImVec2(std::max(1.0F, i_size.x), std::max(1.0F, i_size.y)));
  press.hovered = ImGui::IsItemHovered();
  press.held = ImGui::IsItemActive();
  return press;
}

void Draw::checkBox(const ImVec2& i_at, const float i_row, const bool i_checked,
                    const bool i_hovered, const Look& i_look) {
  const Rect box{i_at, ImVec2(i_at.x + CHECK_BOX, i_at.y + CHECK_BOX)};
  if (i_checked) {
    fill(box, color(i_look, COLOR_TOKEN_ACCENT), corner(i_look));
    // The tick is an icon as wide as the box. It is given room to spare, and
    // the height of the row, where icons sit level with text.
    const float top = i_at.y - (i_row - CHECK_BOX) / 2.0F;
    text({ImVec2(box.min.x, top), ImVec2(box.max.x + SPACING_4, top + i_row)},
         {ICON_CHECK, i_look.fonts.text, color(i_look, COLOR_TOKEN_ON_ACCENT)});
  } else {
    fill(box, color(i_look, i_hovered ? COLOR_TOKEN_HOVER : COLOR_TOKEN_TABLE),
         corner(i_look));
    border(box, color(i_look, COLOR_TOKEN_STRONG), corner(i_look));
  }
}

}  // namespace iv::ui
