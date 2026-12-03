#include "iv/ui/StatusBar.h"

#include <cstdint>
#include <memory>

#include "Draw.h"

namespace iv::ui {

void StatusBar::begin(const char* const i_id, const Look& i_look) {
  const auto flags = static_cast<ImGuiWindowFlags>(
      static_cast<uint32_t>(ImGuiWindowFlags_NoScrollbar) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoScrollWithMouse));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
  ImGui::BeginChild(i_id, ImVec2(0.0F, STATUS_BAR_HEIGHT), ImGuiChildFlags_None,
                    flags);
  ImGui::PopStyleVar();
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const Rect bar{at, ImVec2(at.x + ImGui::GetContentRegionAvail().x,
                            at.y + STATUS_BAR_HEIGHT)};
  Draw::fill(bar, Draw::color(i_look, COLOR_TOKEN_BAR));
  Draw::fill({bar.min, ImVec2(bar.max.x, bar.min.y + 1.0F)},
             Draw::color(i_look, COLOR_TOKEN_LINE));
  ImGui::PushFont(i_look.fonts.text.font, i_look.fonts.header.size);
  ImGui::PushStyleColor(ImGuiCol_Text, Draw::color(i_look, COLOR_TOKEN_DIM));
  ImGui::SetCursorScreenPos(
      ImVec2(at.x + SPACING_8,
             at.y + (STATUS_BAR_HEIGHT - i_look.fonts.header.size) / 2.0F));
}

void StatusBar::text(const std::string_view i_text, const Look& i_look,
                     const bool i_wrong) {
  if (i_wrong) {
    ImGui::PushStyleColor(ImGuiCol_Text, Draw::mark(i_look, MARK_COLOR_RED));
  }
  ImGui::TextUnformatted(std::to_address(i_text.begin()),
                         std::to_address(i_text.end()));
  if (i_wrong) {
    ImGui::PopStyleColor();
  }
}

void StatusBar::end() {
  ImGui::PopStyleColor();
  ImGui::PopFont();
  ImGui::EndChild();
}

}  // namespace iv::ui
