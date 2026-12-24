#include "iv/ui/SwatchPicker.h"

#include <cstdint>

#include "Draw.h"

namespace iv::ui {
namespace {

constexpr float SWATCH = 18.0F;

}  // namespace

std::optional<MarkColor> SwatchPicker::draw(const SwatchPickerSpec& i_spec,
                                            const Look& i_look) {
  std::optional<MarkColor> clicked;
  ImGui::PushID(i_spec.id);
  ImGui::BeginGroup();
  for (uint8_t i = 0U; i < MARK_COLOR_MAX; ++i) {
    const auto color = static_cast<MarkColor>(i);
    if (i > 0U) {
      ImGui::SameLine(0.0F, SPACING_8);
    }
    ImGui::PushID(static_cast<int>(i));
    const Press press = Draw::press("swatch", ImVec2(SWATCH, SWATCH));
    ImGui::PopID();
    Draw::fill(press.area, Draw::mark(i_look, color), Draw::corner(i_look));
    // A ring around the one chosen, or the one under the mouse.
    const bool chosen = i_spec.chosen == color;
    if (chosen || press.hovered) {
      const Rect ring{
          ImVec2(press.area.min.x - SPACING_2, press.area.min.y - SPACING_2),
          ImVec2(press.area.max.x + SPACING_2, press.area.max.y + SPACING_2)};
      Draw::border(
          ring,
          Draw::color(i_look, chosen ? COLOR_TOKEN_FOCUS : COLOR_TOKEN_STRONG),
          Draw::corner(i_look));
    }
    if (press.clicked) {
      clicked = color;
    }
  }
  ImGui::EndGroup();
  ImGui::PopID();
  return clicked;
}

}  // namespace iv::ui
