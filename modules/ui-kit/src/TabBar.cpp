#include "iv/ui/TabBar.h"

#include "Draw.h"

namespace iv::ui {
namespace {

constexpr float BAR_HEIGHT = CONTROL_HEIGHT + SPACING_8;
constexpr float UNDERLINE = 2.0F;

}  // namespace

std::optional<uint32_t> TabBar::draw(const TabBarSpec& i_spec,
                                     const Look& i_look) {
  std::optional<uint32_t> clicked;
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const Rect bar{at, ImVec2(at.x + width, at.y + BAR_HEIGHT)};
  Draw::fill(bar, Draw::color(i_look, COLOR_TOKEN_BAR));
  Draw::fill({ImVec2(bar.min.x, bar.max.y - 1.0F), bar.max},
             Draw::color(i_look, COLOR_TOKEN_LINE));

  ImGui::PushID(i_spec.id);
  float left = at.x;
  for (uint32_t i = 0U; i < i_spec.labels.size(); ++i) {
    const std::string_view label = i_spec.labels[i];
    const float text = Draw::width(i_look.fonts.text, label);
    const float tab = text + SPACING_12 * 2.0F;
    ImGui::SetCursorScreenPos(ImVec2(left, at.y));
    ImGui::PushID(static_cast<int>(i));
    const Press press = Draw::press("tab", ImVec2(tab, BAR_HEIGHT - 1.0F));
    ImGui::PopID();
    const bool chosen = i == i_spec.chosen;
    if (!chosen && press.hovered) {
      Draw::fill(press.area, Draw::color(i_look, COLOR_TOKEN_HOVER));
    }
    Draw::text(
        {ImVec2(press.area.min.x + SPACING_12, press.area.min.y),
         press.area.max},
        {label, i_look.fonts.text,
         Draw::color(i_look, chosen ? COLOR_TOKEN_TEXT : COLOR_TOKEN_DIM)});
    if (chosen) {
      Draw::fill({ImVec2(press.area.min.x, bar.max.y - UNDERLINE),
                  ImVec2(press.area.max.x, bar.max.y)},
                 Draw::color(i_look, COLOR_TOKEN_ACCENT));
    }
    if (press.clicked && !chosen) {
      clicked = i;
    }
    left += tab;
  }
  ImGui::PopID();
  ImGui::SetCursorScreenPos(at);
  ImGui::Dummy(ImVec2(width, BAR_HEIGHT));
  return clicked;
}

}  // namespace iv::ui
