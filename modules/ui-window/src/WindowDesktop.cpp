// The parts of Window for a system where a program may sleep.

#include <SDL3/SDL.h>
#include <imgui.h>

#include <algorithm>

#include "WindowTiming.h"
#include "iv/ui/Window.h"

namespace iv::ui {

void Window::setUpPlatform() {}

void Window::setClipboard(const std::string& i_text) {
  SDL_SetClipboardText(i_text.c_str());
}

bool Window::waitForWork() {
  SDL_Event event;
  if (m_framesLeft == 0U) {
    // -1 waits for as long as it takes.
    int32_t timeout = ImGui::GetIO().WantTextInput ? BLINK_WAIT_MS : -1;
    if (m_redrawWithin) {
      const auto wanted = static_cast<int32_t>(*m_redrawWithin);
      timeout = timeout < 0 ? wanted : std::min(timeout, wanted);
    }
    if (SDL_WaitEventTimeout(&event, timeout)) {
      handle(event);
    }
  }
  m_redrawWithin.reset();
  while (SDL_PollEvent(&event)) {
    handle(event);
  }
  if (m_framesLeft > 0U) {
    --m_framesLeft;
  }
  return true;
}

}  // namespace iv::ui
