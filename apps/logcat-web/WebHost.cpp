#include "WebHost.h"

#include <utility>

namespace iv::web {

WebHost::WebHost(Choose i_choose, ui::Window& i_window, OpenWindow i_openWindow)
    : m_choose(std::move(i_choose)),
      m_window(i_window),
      m_openWindow(std::move(i_openWindow)) {}

bool WebHost::openWindow(const std::string& i_ticket) {
  return m_openWindow && m_openWindow(i_ticket);
}

void WebHost::chooseFiles(FilesDone i_done) {
  // The answer comes between frames, so the window has to be woken for it.
  m_choose([done = std::move(i_done),
            wake = m_window.waker()](std::vector<ports::FileRef> i_files) {
    done(std::move(i_files));
    wake();
  });
}

void WebHost::setClipboard(const std::string& i_text) {
  m_window.setClipboard(i_text);
}

}  // namespace iv::web
