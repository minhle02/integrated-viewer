#include "iv/ui/SidePanel.h"

#include "Draw.h"

namespace iv::ui {
namespace {

constexpr float HEADER_HEIGHT = CONTROL_HEIGHT + SPACING_8;

}  // namespace

void SidePanel::begin(const SidePanelSpec& i_spec, const Look& i_look) {
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
  ImGui::PushStyleColor(ImGuiCol_ChildBg,
                        Draw::color(i_look, COLOR_TOKEN_PANEL));
  ImGui::BeginChild(i_spec.id, ImVec2(i_spec.width, i_spec.height));
  ImGui::PopStyleColor();
  ImGui::PopStyleVar();
  // Rows and sections meet without gaps.
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(SPACING_8, 0.0F));
}

void SidePanel::header(const std::string_view i_title, const Look& i_look,
                       const std::function<void()>& i_controls) {
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const Rect bar{at, ImVec2(at.x + width, at.y + HEADER_HEIGHT)};
  Draw::fill(bar, Draw::color(i_look, COLOR_TOKEN_BAR));
  Draw::fill({ImVec2(bar.min.x, bar.max.y - 1.0F), bar.max},
             Draw::color(i_look, COLOR_TOKEN_LINE));
  const float title = Draw::width(i_look.fonts.header, i_title);
  Draw::text(
      {ImVec2(at.x + SPACING_8, at.y), bar.max},
      {i_title, i_look.fonts.header, Draw::color(i_look, COLOR_TOKEN_TEXT)});
  if (i_controls) {
    // In the middle of the bar's height, after the title.
    // Under no title, the controls start where a title would.
    const float start =
        i_title.empty() ? SPACING_8 : SPACING_8 + title + SPACING_12;
    ImGui::SetCursorScreenPos(ImVec2(at.x + start, at.y + SPACING_4));
    ImGui::BeginGroup();
    i_controls();
    ImGui::EndGroup();
  }
  ImGui::SetCursorScreenPos(at);
  ImGui::Dummy(ImVec2(width, HEADER_HEIGHT));
}

void SidePanel::end() {
  ImGui::PopStyleVar();
  ImGui::EndChild();
}

}  // namespace iv::ui
