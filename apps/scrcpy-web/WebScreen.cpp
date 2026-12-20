#include "WebScreen.h"

#include <imgui.h>

namespace iv::scrcpy {

void WebScreen::draw(const Rect& i_rect, const bool i_dimmed) {
  if (i_dimmed || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) {
    hide();
    return;
  }
  if (m_video == nullptr) {
    return;
  }
  const ImVec2 display = ImGui::GetIO().DisplaySize;
  if (m_shown && i_rect.x == m_rect.x && i_rect.y == m_rect.y &&
      i_rect.width == m_rect.width && i_rect.height == m_rect.height &&
      display.x == m_displayWidth && display.y == m_displayHeight) {
    return;
  }
  m_video->place(i_rect.x, i_rect.y, i_rect.width, i_rect.height, display.x,
                 display.y);
  m_shown = true;
  m_rect = i_rect;
  m_displayWidth = display.x;
  m_displayHeight = display.y;
}

void WebScreen::hide() {
  if (m_video != nullptr && m_shown) {
    m_video->hide();
    m_shown = false;
  }
}

}  // namespace iv::scrcpy
