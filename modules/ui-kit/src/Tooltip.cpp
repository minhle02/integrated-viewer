#include "iv/ui/Tooltip.h"

#include <imgui.h>

#include <string>

namespace iv::ui {

void Tooltip::show(const std::string_view i_text) {
  if (!i_text.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
    const std::string text(i_text);
    ImGui::SetTooltip("%s", text.c_str());
  }
}

}  // namespace iv::ui
