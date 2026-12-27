#include "iv/ui/Switch.h"

#include <imgui.h>

#include "Draw.h"
#include "iv/ui/Tooltip.h"

namespace iv::ui {
namespace {

// The gap between the knob and the edge of the track.
constexpr float KNOB_GAP = 2.0F;

}  // namespace

bool Switch::draw(const SwitchSpec& i_spec, const Look& i_look) {
  float width = TRACK_WIDTH;
  if (!i_spec.label.empty()) {
    width += SPACING_8 + Draw::width(i_look.fonts.text, i_spec.label);
  }
  const Press press = Draw::press(i_spec.id, ImVec2(width, CONTROL_HEIGHT));

  const float top = press.area.min.y + (CONTROL_HEIGHT - TRACK_HEIGHT) / 2.0F;
  const Rect track{ImVec2(press.area.min.x, top),
                   ImVec2(press.area.min.x + TRACK_WIDTH, top + TRACK_HEIGHT)};
  const float round = TRACK_HEIGHT / 2.0F;
  const float radius = round - KNOB_GAP;
  const float knobY = top + round;
  if (i_spec.on) {
    Draw::fill(track, Draw::color(i_look, COLOR_TOKEN_ACCENT), round);
    ImGui::GetWindowDrawList()->AddCircleFilled(
        ImVec2(track.max.x - round, knobY), radius,
        Draw::color(i_look, COLOR_TOKEN_ON_ACCENT));
  } else {
    Draw::fill(track,
               Draw::color(i_look, press.hovered ? COLOR_TOKEN_DIM
                                                 : COLOR_TOKEN_STRONG),
               round);
    ImGui::GetWindowDrawList()->AddCircleFilled(
        ImVec2(track.min.x + round, knobY), radius,
        Draw::color(i_look, COLOR_TOKEN_PANEL));
  }
  if (!i_spec.label.empty()) {
    const float left = track.max.x + SPACING_8;
    Draw::text({ImVec2(left, press.area.min.y), press.area.max},
               {i_spec.label, i_look.fonts.text,
                Draw::color(i_look, COLOR_TOKEN_TEXT)});
  }
  if (press.hovered && !i_spec.tooltip.empty()) {
    Tooltip::show(i_spec.tooltip);
  }
  return press.clicked;
}

}  // namespace iv::ui
