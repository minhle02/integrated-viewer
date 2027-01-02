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

std::expected<void, base::Error> Window::openUrl(const std::string& i_url) {
  if (!SDL_OpenURL(i_url.c_str())) {
    return std::unexpected(
        base::Error{base::ERROR_CODE_UNKNOWN, SDL_GetError()});
  }
  return {};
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
    // After a change of display, a short wait, to draw once more.
    if (m_lateRedraws > 0U) {
      timeout =
          timeout < 0 ? RESCALE_WAIT_MS : std::min(timeout, RESCALE_WAIT_MS);
    }
    if (SDL_WaitEventTimeout(&event, timeout)) {
      handle(event);
    } else if (m_lateRedraws > 0U) {
      --m_lateRedraws;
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
