#pragma once

#include <functional>
#include <string>

#include "iv/logcat/app/Host.h"
#include "iv/ui/Window.h"

namespace iv::web {

// The files to open, and the clipboard. The files are those picked in the
// browser's chooser, or the names of the host of a remote engine.
class WebHost final : public logcat::Host {
 public:
  // Asks for files, and calls back once, later, with them, or with none.
  using Choose = std::function<void(FilesDone)>;
  // Opens a window with a fork ticket. Whether it opened.
  using OpenWindow = std::function<bool(const std::string&)>;

  // i_window must outlive this object, and what i_choose uses too.
  WebHost(Choose i_choose, ui::Window& i_window, OpenWindow i_openWindow = {});

  void chooseFiles(FilesDone i_done) override;
  void setClipboard(const std::string& i_text) override;
  bool openWindow(const std::string& i_ticket) override;

 private:
  Choose m_choose;
  ui::Window& m_window;
  OpenWindow m_openWindow;
};

}  // namespace iv::web
