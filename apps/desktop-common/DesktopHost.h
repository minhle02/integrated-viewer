#pragma once

#include <functional>
#include <string>

#include "iv/logcat/app/FileDialogs.h"
#include "iv/logcat/app/Host.h"
#include "iv/ui/Window.h"

namespace iv::desktop {

// The file and folder choosers and the clipboard of the window, and the new
// windows of the app, if it has a way to open them.
class DesktopHost final : public logcat::Host, public logcat::FileDialogs {
 public:
  // Opens a window with a fork ticket. Whether it opened.
  using OpenWindow = std::function<bool(const std::string&)>;

  // i_window must outlive this object.
  explicit DesktopHost(ui::Window& i_window, OpenWindow i_openWindow = {});

  void chooseFiles(FilesDone i_done) override;
  void setClipboard(const std::string& i_text) override;
  bool openWindow(const std::string& i_ticket) override;
  void chooseFolder(FolderDone i_done) override;
  void chooseSaveFile(const std::string& i_suggestedName,
                      FileNamed i_done) override;

 private:
  ui::Window& m_window;
  OpenWindow m_openWindow;
};

}  // namespace iv::desktop
