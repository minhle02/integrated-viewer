#include "iv/ui/Toolbar.h"

#include <cstdint>

#include "Draw.h"

namespace iv::ui {

namespace {

// What the controls of i_rows rows take, from the top of the first to the
// bottom of the last.
float contentHeight(const uint32_t i_rows) {
  return CONTROL_HEIGHT * static_cast<float>(i_rows) +
         TOOLBAR_ROW_GAP * static_cast<float>(i_rows - 1U);
}

// Room above and below the controls: that of a bar of one row.
constexpr float PADDING = (TOOLBAR_HEIGHT - CONTROL_HEIGHT) / 2.0F;

}  // namespace

void Toolbar::begin(const char* const i_id, const Look& i_look,
                    const uint32_t i_rows) {
  const float height = contentHeight(i_rows) + PADDING * 2.0F;
  const auto flags = static_cast<ImGuiWindowFlags>(
      static_cast<uint32_t>(ImGuiWindowFlags_NoScrollbar) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoScrollWithMouse));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
  ImGui::BeginChild(i_id, ImVec2(0.0F, height), ImGuiChildFlags_None, flags);
  ImGui::PopStyleVar();
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const Rect bar{at, ImVec2(at.x + ImGui::GetContentRegionAvail().x,
                            at.y + height)};
  Draw::fill(bar, Draw::color(i_look, COLOR_TOKEN_BAR));
  Draw::fill({ImVec2(bar.min.x, bar.max.y - 1.0F), bar.max},
             Draw::color(i_look, COLOR_TOKEN_LINE));
  // Controls sit in the middle of the bar.
  ImGui::SetCursorScreenPos(ImVec2(at.x + SPACING_8, at.y + PADDING));
}

void Toolbar::divider(const Look& i_look, const uint32_t i_rows) {
  ImGui::SameLine(0.0F, SPACING_12);
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float height = contentHeight(i_rows);
  Draw::fill({at, ImVec2(at.x + 1.0F, at.y + height)},
             Draw::color(i_look, COLOR_TOKEN_STRONG));
  ImGui::Dummy(ImVec2(1.0F, height));
  ImGui::SameLine(0.0F, SPACING_12);
}

void Toolbar::end() { ImGui::EndChild(); }

}  // namespace iv::ui
