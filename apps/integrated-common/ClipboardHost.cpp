#include "ClipboardHost.h"

#include <vector>

namespace iv::apps {

void ClipboardHost::chooseFiles(FilesDone i_done) { i_done({}); }

void ClipboardHost::setClipboard(const std::string& i_text) {
  m_clipboard(i_text);
}

}  // namespace iv::apps
