#include "WebConfigHost.h"

#include <utility>

#include "iv/platform/BrowserText.h"

namespace iv::apps {

void WebConfigHost::chooseFile(const size_t i_mostBytes,
                               std::function<void(config::ChosenFile)> i_done) {
  // The answer comes between frames, so the window has to be woken for it.
  platform::BrowserText::pick(
      i_mostBytes, [done = std::move(i_done), wake = m_window.waker()](
                       platform::BrowserText::Picked i_picked) {
        done({.name = std::move(i_picked.name),
              .content = std::move(i_picked.content),
              .error = std::move(i_picked.error)});
        wake();
      });
}

void WebConfigHost::saveFile(const config::SavedFile& i_file) {
  platform::BrowserText::download({.name = i_file.name, .text = i_file.text});
}

void WebConfigHost::setClipboard(const std::string& i_text) {
  m_window.setClipboard(i_text);
}

void WebConfigHost::reload() { platform::BrowserText::reloadPage(); }

}  // namespace iv::apps
