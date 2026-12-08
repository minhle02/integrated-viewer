#include "WebHost.h"

#include <filesystem>
#include <utility>
#include <vector>

namespace iv::web {

WebHost::WebHost(Choose i_choose, ui::Window& i_window)
    : m_choose(std::move(i_choose)), m_window(i_window) {}

void WebHost::chooseFiles(FilesDone i_done) {
  // The answer comes between frames, so the window has to be woken for it.
  m_choose([done = std::move(i_done), wake = m_window.waker()](
               std::vector<std::filesystem::path> i_paths) {
    done(std::move(i_paths));
    wake();
  });
}

void WebHost::setClipboard(const std::string& i_text) {
  m_window.setClipboard(i_text);
}

}  // namespace iv::web
