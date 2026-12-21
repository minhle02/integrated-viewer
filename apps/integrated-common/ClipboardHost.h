#pragma once

#include <functional>
#include <string>
#include <utility>

#include "iv/logcat/app/Host.h"

namespace iv::apps {

// The host of the logcat widget: the clipboard of the window, and no chooser
// of files, as the widget has no way to open files.
class ClipboardHost final : public logcat::Host {
 public:
  using Clipboard = std::function<void(const std::string&)>;

  explicit ClipboardHost(Clipboard i_clipboard)
      : m_clipboard(std::move(i_clipboard)) {}

  // Gives no files, at once.
  void chooseFiles(FilesDone i_done) override;
  void setClipboard(const std::string& i_text) override;

 private:
  Clipboard m_clipboard;
};

}  // namespace iv::apps
