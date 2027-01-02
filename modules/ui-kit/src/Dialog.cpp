#include "iv/ui/Dialog.h"

#include <imgui_internal.h>  // whether a dialog is open

#include <cstdint>

#include "Draw.h"

namespace iv::ui {

DialogResult Dialog::begin(const DialogSpec& i_spec, const Look& i_look) {
  if (i_spec.open && !ImGui::IsPopupOpen(i_spec.id)) {
    ImGui::OpenPopup(i_spec.id);
  }
  const ImGuiViewport& viewport = *ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(viewport.GetCenter(), ImGuiCond_Always,
                          ImVec2(0.5F, 0.5F));
  ImGui::SetNextWindowSize(ImVec2(i_spec.width, 0.0F));
  const auto flags = static_cast<ImGuiWindowFlags>(
      static_cast<uint32_t>(ImGuiWindowFlags_NoTitleBar) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoResize) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoSavedSettings));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                      ImVec2(SPACING_16, SPACING_16));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0F);
  const bool shown = ImGui::BeginPopupModal(i_spec.id, nullptr, flags);
  ImGui::PopStyleVar(2);
  if (!shown) {
    return {};
  }
  if (!i_spec.open) {
    ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    return {};
  }
  // The content's spacing, until end().
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(SPACING_8, SPACING_8));
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  ImGui::Dummy(ImVec2(width, CONTROL_HEIGHT));
  Draw::text(
      {at, ImVec2(at.x + width, at.y + CONTROL_HEIGHT)},
      {i_spec.title, i_look.fonts.text, Draw::color(i_look, COLOR_TOKEN_TEXT)});
  // Escape in a text field only leaves the field.
  const bool dismissed =
      !ImGui::IsAnyItemActive() && ImGui::IsKeyPressed(ImGuiKey_Escape, false);
  const bool accepted =
      !ImGui::IsAnyItemActive() && ImGui::IsKeyPressed(ImGuiKey_Enter, false);
  return {true, dismissed, accepted};
}

void Dialog::end() {
  ImGui::PopStyleVar();
  ImGui::EndPopup();
}

bool Dialog::isOpen() { return ImGui::GetTopMostPopupModal() != nullptr; }

}  // namespace iv::ui
