#pragma once

#include <cstddef>
#include <functional>
#include <string>

#include "iv/config/app/ConfigHost.h"
#include "iv/ui/Window.h"

namespace iv::desktop {

// The file dialogs and the clipboard of the window, for the export and import
// windows and for the plugins.
class DesktopConfigHost final : public config::ConfigHost {
 public:
  // i_window must outlive this object.
  explicit DesktopConfigHost(ui::Window& i_window) : m_window(i_window) {}

  void chooseFile(size_t i_mostBytes,
                  std::function<void(config::ChosenFile)> i_done) override;
  void saveFile(const config::SavedFile& i_file) override;
  void setClipboard(const std::string& i_text) override;
  bool canReload() const override { return false; }
  void reload() override {}

 private:
  ui::Window& m_window;
};

}  // namespace iv::desktop
