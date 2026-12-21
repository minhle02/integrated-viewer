#pragma once

#include <string>

#include "iv/logcat/app/FileDialogs.h"
#include "iv/logcat/app/Host.h"
#include "iv/ui/Window.h"

namespace iv::desktop {

// The file and folder choosers and the clipboard of the window.
class DesktopHost final : public logcat::Host, public logcat::FileDialogs {
 public:
  // i_window must outlive this object.
  explicit DesktopHost(ui::Window& i_window);

  void chooseFiles(FilesDone i_done) override;
  void setClipboard(const std::string& i_text) override;
  void chooseFolder(FolderDone i_done) override;
  void chooseSaveFile(const std::string& i_suggestedName,
                      FileNamed i_done) override;

 private:
  ui::Window& m_window;
};

}  // namespace iv::desktop
