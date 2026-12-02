#include "Gallery.h"

#include <imgui.h>
#include <imgui_stdlib.h>

#include <format>

namespace iv::gallery {

void Gallery::draw() {
  const ImGuiViewport& viewport = *ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(viewport.WorkPos);
  ImGui::SetNextWindowSize(viewport.WorkSize);
  ImGui::Begin("Gallery", nullptr, ImGuiWindowFlags_NoDecoration);

  ImGui::TextUnformatted("UI kit gallery. No components yet.");

  ImGui::SeparatorText("Korean input check");
  ImGui::TextUnformatted("Sample: 안녕하세요, 로그 뷰어 (error: 오류)");
  if (ImGui::InputText("first field", &m_first,
                       ImGuiInputTextFlags_EnterReturnsTrue)) {
    m_entered = m_first;
    ++m_enterCount;
  }
  ImGui::InputText("second field", &m_second);

  const std::string received =
      std::format("first field holds {} bytes: {}", m_first.size(), m_first);
  ImGui::TextUnformatted(received.c_str());
  const std::string entered = std::format(
      "Enter pressed {} times, last with: {}", m_enterCount, m_entered);
  ImGui::TextUnformatted(entered.c_str());

  ImGui::End();
}

}  // namespace iv::gallery
