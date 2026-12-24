#include "iv/ui/FullWindow.h"

#include <imgui.h>

#include <cstdint>

namespace iv::ui {

void FullWindow::begin(const char* const i_id) {
  const ImGuiViewport& viewport = *ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(viewport.WorkPos);
  ImGui::SetNextWindowSize(viewport.WorkSize);
  const auto flags = static_cast<ImGuiWindowFlags>(
      static_cast<uint32_t>(ImGuiWindowFlags_NoDecoration) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoMove) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoSavedSettings) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoBringToFrontOnFocus));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0F);
  ImGui::Begin(i_id, nullptr, flags);
  ImGui::PopStyleVar(2);
}

void FullWindow::end() { ImGui::End(); }

}  // namespace iv::ui
