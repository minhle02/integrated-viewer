#pragma once

#include <string>

#include "iv/logcat/app/Host.h"
#include "iv/ui/Window.h"

namespace iv::desktop {

// The file chooser and clipboard of the window.
class DesktopHost final : public logcat::Host {
 public:
  // i_window must outlive this object.
  explicit DesktopHost(ui::Window& i_window);

  void chooseFiles(FilesDone i_done) override;
  void setClipboard(const std::string& i_text) override;

 private:
  ui::Window& m_window;
};

}  // namespace iv::desktop
