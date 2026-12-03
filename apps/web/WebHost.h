#pragma once

#include <string>

#include "iv/logcat/app/Host.h"
#include "iv/platform/BrowserFilePicker.h"
#include "iv/ui/Window.h"

namespace iv::web {

// The browser's file chooser, and the clipboard.
class WebHost final : public logcat::Host {
 public:
  // Both must outlive this object.
  WebHost(platform::BrowserFilePicker& i_picker, ui::Window& i_window);

  void chooseFiles(FilesDone i_done) override;
  void setClipboard(const std::string& i_text) override;

 private:
  platform::BrowserFilePicker& m_picker;
  ui::Window& m_window;
};

}  // namespace iv::web
