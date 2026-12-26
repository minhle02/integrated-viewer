#include "WebScreen.h"

#include <imgui.h>
#include <imgui_internal.h>  // the list of windows

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace iv::scrcpy {
namespace {

bool same(const platform::VideoHole& i_one, const platform::VideoHole& i_two) {
  return i_one.x == i_two.x && i_one.y == i_two.y &&
         i_one.width == i_two.width && i_one.height == i_two.height;
}

}  // namespace

void WebScreen::draw(const Rect& i_rect, const bool i_dimmed) {
  if (i_dimmed) {
    hide();
    return;
  }
  m_pending = true;
  m_rect = i_rect;
}

void WebScreen::hide() {
  m_pending = false;
  if (m_video != nullptr && m_shown) {
    m_video->hide();
    m_shown = false;
  }
}

std::vector<platform::VideoHole> WebScreen::holes(const Rect& i_picture) const {
  std::vector<platform::VideoHole> out;
  const ImGuiContext& context = *ImGui::GetCurrentContext();
  for (const ImGuiWindow* const window : context.Windows) {
    // A child is part of its parent, which is a hole or the viewer's own. (The
    // viewer's window is under the canvas, by design.)
    // Dear ImGui's own "Debug" window, made for calls outside any window, is
    // active until the end of the frame, though it is never drawn.
    if (!window->Active || window->Hidden || window->Collapsed ||
        window->IsFallbackWindow ||
        (static_cast<uint32_t>(window->Flags) &
         static_cast<uint32_t>(ImGuiWindowFlags_ChildWindow)) != 0U) {
      continue;
    }
    if (std::strcmp(window->Name, m_viewerWindow) == 0) {
      continue;
    }
    const platform::VideoHole hole{window->Pos.x, window->Pos.y, window->Size.x,
                                   window->Size.y};
    const bool over = hole.x < i_picture.x + i_picture.width &&
                      hole.x + hole.width > i_picture.x &&
                      hole.y < i_picture.y + i_picture.height &&
                      hole.y + hole.height > i_picture.y;
    if (over) {
      out.push_back(hole);
    }
  }
  return out;
}

void WebScreen::afterFrame() {
  if (!m_pending) {
    return;
  }
  m_pending = false;
  if (m_video == nullptr) {
    return;
  }
  const ImVec2 display = ImGui::GetIO().DisplaySize;
  const std::vector<platform::VideoHole> now = holes(m_rect);
  if (m_shown && m_placed.x == m_rect.x && m_placed.y == m_rect.y &&
      m_placed.width == m_rect.width && m_placed.height == m_rect.height &&
      display.x == m_displayWidth && display.y == m_displayHeight &&
      std::ranges::equal(now, m_holes, same)) {
    return;
  }
  m_video->place(m_rect.x, m_rect.y, m_rect.width, m_rect.height, display.x,
                 display.y, now);
  m_shown = true;
  m_placed = m_rect;
  m_displayWidth = display.x;
  m_displayHeight = display.y;
  m_holes = now;
}

}  // namespace iv::scrcpy
