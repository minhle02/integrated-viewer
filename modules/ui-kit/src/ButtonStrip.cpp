#include "iv/ui/ButtonStrip.h"

#include <imgui.h>

#include <cstddef>

#include "Draw.h"
#include "iv/ui/Tooltip.h"

namespace iv::ui {
namespace {

constexpr float BUTTON_WIDTH = 20.0F;
// From one button to the next: they share the line between them.
constexpr float STEP = BUTTON_WIDTH - 1.0F;

Rect areaOf(const ImVec2& i_start, const size_t i_index) {
  const float left = i_start.x + STEP * static_cast<float>(i_index);
  return {ImVec2(left, i_start.y),
          ImVec2(left + BUTTON_WIDTH, i_start.y + CONTROL_HEIGHT)};
}

// The corners that are at an end of the strip.
ImDrawFlags cornersOf(const size_t i_index, const size_t i_count) {
  if (i_count == 1U) {
    return ImDrawFlags_RoundAll;
  }
  if (i_index == 0U) {
    return ImDrawFlags_RoundLeft;
  }
  return i_index + 1U == i_count ? ImDrawFlags_RoundRight
                                 : ImDrawFlags_RoundNone;
}

}  // namespace

float ButtonStrip::width(const uint32_t i_count) {
  return i_count == 0U ? 0.0F : STEP * static_cast<float>(i_count) + 1.0F;
}

std::optional<uint32_t> ButtonStrip::draw(const ButtonStripSpec& i_spec,
                                          const Look& i_look) {
  std::optional<uint32_t> clicked;
  const size_t count = i_spec.buttons.size();
  ImDrawList& list = *ImGui::GetWindowDrawList();
  ImGui::PushID(i_spec.id);
  ImGui::BeginGroup();
  const ImVec2 start = ImGui::GetCursorScreenPos();
  const auto edge = [&](const size_t i_index, const ColorToken i_color) {
    const Rect area = areaOf(start, i_index);
    list.AddRect(area.min, area.max, Draw::color(i_look, i_color),
                 Draw::corner(i_look), 1.0F, cornersOf(i_index, count));
  };
  for (size_t index = 0U; index < count; ++index) {
    const StripButton& button = i_spec.buttons[index];
    const Rect area = areaOf(start, index);
    ImGui::SetCursorScreenPos(area.min);
    ImGui::PushID(static_cast<int>(index));
    const Press press =
        Draw::press("button", ImVec2(BUTTON_WIDTH, CONTROL_HEIGHT));
    Tooltip::show(button.tooltip);
    ImGui::PopID();
    if (press.clicked) {
      clicked = static_cast<uint32_t>(index);
    }
    if (button.on || press.hovered) {
      list.AddRectFilled(area.min, area.max,
                         Draw::color(i_look, button.on ? COLOR_TOKEN_SELECTED
                                                       : COLOR_TOKEN_HOVER),
                         Draw::corner(i_look), cornersOf(index, count));
    }
    edge(index, COLOR_TOKEN_LINE);
    uint32_t ink = Draw::color(i_look, COLOR_TOKEN_DIM);
    if (button.on) {
      ink = button.mark ? Draw::mark(i_look, *button.mark)
                        : Draw::color(i_look, COLOR_TOKEN_TEXT);
    }
    const float text = Draw::width(i_look.fonts.text, button.label);
    Draw::text({ImVec2(area.min.x + (BUTTON_WIDTH - text) / 2.0F, area.min.y),
                area.max},
               {button.label, i_look.fonts.text, ink});
  }
  // Last, so that a neighbor does not cover the line they share.
  for (size_t index = 0U; index < count; ++index) {
    if (i_spec.buttons[index].on) {
      edge(index, COLOR_TOKEN_FOCUS);
    }
  }
  ImGui::EndGroup();
  ImGui::PopID();
  return clicked;
}

}  // namespace iv::ui
