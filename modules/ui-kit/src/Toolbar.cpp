#include "iv/ui/Toolbar.h"

#include <cstdint>

#include "Draw.h"

namespace iv::ui {

void Toolbar::begin(const char* const i_id, const Look& i_look) {
  const auto flags = static_cast<ImGuiWindowFlags>(
      static_cast<uint32_t>(ImGuiWindowFlags_NoScrollbar) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoScrollWithMouse));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
  ImGui::BeginChild(i_id, ImVec2(0.0F, TOOLBAR_HEIGHT), ImGuiChildFlags_None,
                    flags);
  ImGui::PopStyleVar();
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const Rect bar{at, ImVec2(at.x + ImGui::GetContentRegionAvail().x,
                            at.y + TOOLBAR_HEIGHT)};
  Draw::fill(bar, Draw::color(i_look, COLOR_TOKEN_BAR));
  Draw::fill({ImVec2(bar.min.x, bar.max.y - 1.0F), bar.max},
             Draw::color(i_look, COLOR_TOKEN_LINE));
  // Controls sit in the middle of the bar.
  ImGui::SetCursorScreenPos(ImVec2(
      at.x + SPACING_8, at.y + (TOOLBAR_HEIGHT - CONTROL_HEIGHT) / 2.0F));
}

void Toolbar::end() { ImGui::EndChild(); }

}  // namespace iv::ui
