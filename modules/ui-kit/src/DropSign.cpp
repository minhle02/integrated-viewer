#include "iv/ui/DropSign.h"

#include <cstdint>

#include "Draw.h"

namespace iv::ui {
namespace {

constexpr float EDGE = 1.0F;
constexpr float EDGE_OVER = 2.0F;

}  // namespace

void DropSign::draw(const DropSignSpec& i_spec, const Look& i_look) {
  const Rect area{ImVec2(i_spec.left, i_spec.top),
                  ImVec2(i_spec.right, i_spec.bottom)};
  const ImVec2 size(area.max.x - area.min.x, area.max.y - area.min.y);
  if (size.x < 1.0F || size.y < 1.0F) {
    return;
  }
  ImGui::SetNextWindowPos(area.min);
  ImGui::SetNextWindowSize(size);
  const auto flags = static_cast<ImGuiWindowFlags>(
      static_cast<uint32_t>(ImGuiWindowFlags_NoDecoration) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoBackground) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoInputs) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoFocusOnAppearing) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoSavedSettings));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0F);
  ImGui::Begin("drop-sign", nullptr, flags);
  ImGui::PopStyleVar(2);

  // The shade that is behind a dialog.
  Draw::fill(area, ImGui::GetColorU32(ImGuiCol_ModalWindowDimBg));
  Draw::border(
      area,
      Draw::color(i_look, i_spec.over ? COLOR_TOKEN_FOCUS : COLOR_TOKEN_STRONG),
      0.0F, i_spec.over ? EDGE_OVER : EDGE);

  const float text = Draw::width(i_look.fonts.text, i_spec.text);
  const ImVec2 middle(area.min.x + size.x / 2.0F, area.min.y + size.y / 2.0F);
  const ImVec2 half(text / 2.0F + SPACING_16,
                    CONTROL_HEIGHT / 2.0F + SPACING_8);
  const Rect box{ImVec2(middle.x - half.x, middle.y - half.y),
                 ImVec2(middle.x + half.x, middle.y + half.y)};
  Draw::fill(box, Draw::color(i_look, COLOR_TOKEN_RAISED),
             Draw::popupCorner(i_look));
  Draw::border(box, Draw::color(i_look, COLOR_TOKEN_STRONG),
               Draw::popupCorner(i_look));
  // A little wider than the text, so that it is not cut.
  Draw::text(
      {ImVec2(middle.x - text / 2.0F, box.min.y), ImVec2(box.max.x, box.max.y)},
      {i_spec.text, i_look.fonts.text, Draw::color(i_look, COLOR_TOKEN_TEXT)});
  ImGui::End();
}

}  // namespace iv::ui
