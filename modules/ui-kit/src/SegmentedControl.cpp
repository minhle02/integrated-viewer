#include "iv/ui/SegmentedControl.h"

#include "Draw.h"

namespace iv::ui {

namespace {

float segmentWidth(const std::string_view i_label, const Look& i_look) {
  return Draw::width(i_look.fonts.text, i_label) + SPACING_12 * 2.0F;
}

}  // namespace

float SegmentedControl::width(const SegmentedControlSpec& i_spec,
                              const Look& i_look) {
  float total = 0.0F;
  for (const std::string_view label : i_spec.labels) {
    total += segmentWidth(label, i_look);
  }
  return total;
}

std::optional<uint32_t> SegmentedControl::draw(
    const SegmentedControlSpec& i_spec, const Look& i_look) {
  std::optional<uint32_t> clicked;
  const uint32_t edge = Draw::color(i_look, COLOR_TOKEN_STRONG);
  ImGui::PushID(i_spec.id);
  ImGui::BeginGroup();
  for (uint32_t i = 0U; i < i_spec.labels.size(); ++i) {
    const std::string_view label = i_spec.labels[i];
    if (i > 0U) {
      // Segments share their edges.
      ImGui::SameLine(0.0F, 0.0F);
    }
    ImGui::PushID(static_cast<int>(i));
    const Press press = Draw::press(
        "segment", ImVec2(segmentWidth(label, i_look), CONTROL_HEIGHT));
    ImGui::PopID();
    const bool chosen = i == i_spec.chosen;
    if (chosen) {
      Draw::fill(press.area, Draw::color(i_look, COLOR_TOKEN_SELECTED));
    } else if (press.hovered) {
      Draw::fill(press.area, Draw::color(i_look, COLOR_TOKEN_HOVER));
    }
    Draw::border(press.area, edge);
    Draw::text(
        {ImVec2(press.area.min.x + SPACING_12, press.area.min.y),
         press.area.max},
        {label, i_look.fonts.text,
         Draw::color(i_look, chosen ? COLOR_TOKEN_TEXT : COLOR_TOKEN_DIM)});
    if (press.clicked && !chosen) {
      clicked = i;
    }
  }
  ImGui::EndGroup();
  ImGui::PopID();
  return clicked;
}

}  // namespace iv::ui
