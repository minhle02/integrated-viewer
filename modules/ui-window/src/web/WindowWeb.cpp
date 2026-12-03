// The parts of Window for a browser, where nothing may sleep, and where SDL
// reaches neither the system's clipboard nor its keyboard conventions.

#include <SDL3/SDL.h>
#include <emscripten/em_macros.h>
#include <imgui.h>

#include <cstdint>

#include "../WindowTiming.h"
#include "iv/ui/Window.h"

extern "C" {

// In WindowWeb.js.
int32_t ivWebIsMac();
void ivWebWriteClipboard(const char* const i_text);
// Calls ivWebPasted with the text of every paste into the page.
void ivWebListenForPaste();

// The browser hands out its clipboard only in a paste. It comes before the
// frame that sees the keys, so Dear ImGui finds the text where it looks.
EMSCRIPTEN_KEEPALIVE void ivWebPasted(const char* const i_text) {
  SDL_SetClipboardText(i_text);
}

}  // extern "C"

namespace iv::ui {
namespace {

// Kept by SDL too, for pasting within the app.
void copyText(const char* const i_text) {
  SDL_SetClipboardText(i_text);
  ivWebWriteClipboard(i_text);
}

}  // namespace

void Window::setUpPlatform() {
  // Dear ImGui decides this when it is compiled, and a browser runs anywhere.
  ImGui::GetIO().ConfigMacOSXBehaviors = ivWebIsMac() != 0;
  ImGui::GetPlatformIO().Platform_SetClipboardTextFn =
      [](ImGuiContext*, const char* i_text) { copyText(i_text); };
  ivWebListenForPaste();
}

void Window::setClipboard(const std::string& i_text) {
  copyText(i_text.c_str());
}

bool Window::waitForWork() {
  const uint64_t now = SDL_GetTicks();
  // Kept from the first time it is asked, since a call that draws nothing is
  // followed by the same request again.
  if (m_redrawWithin && !m_redrawAt) {
    m_redrawAt = now + *m_redrawWithin;
  }
  m_redrawWithin.reset();

  SDL_Event event;
  while (SDL_PollEvent(&event)) {
    handle(event);
  }

  const bool timeUp = m_redrawAt && now >= *m_redrawAt;
  const bool blinks = ImGui::GetIO().WantTextInput &&
                      now - m_drawnAt >= static_cast<uint64_t>(BLINK_WAIT_MS);
  if (m_framesLeft == 0U && !timeUp && !blinks) {
    return false;
  }
  if (m_framesLeft > 0U) {
    --m_framesLeft;
  }
  m_redrawAt.reset();
  m_drawnAt = now;
  return true;
}

}  // namespace iv::ui
