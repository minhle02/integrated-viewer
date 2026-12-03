#include "DesktopHost.h"

#include <utility>

namespace iv::desktop {

DesktopHost::DesktopHost(ui::Window& i_window) : m_window(i_window) {}

void DesktopHost::chooseFiles(FilesDone i_done) {
  m_window.chooseFiles(std::move(i_done));
}

void DesktopHost::setClipboard(const std::string& i_text) {
  m_window.setClipboard(i_text);
}

}  // namespace iv::desktop
