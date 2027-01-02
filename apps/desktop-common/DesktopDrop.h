#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <vector>

#include "LogDrop.h"
#include "iv/logcat/app/AppMsg.h"
#include "iv/logcat/ui/DropZone.h"
#include "iv/ports/Executor.h"
#include "iv/ui/Look.h"
#include "iv/ui/Window.h"

namespace iv::desktop {

// Files and folders of the system dropped on the log of a desktop app.
class DesktopDrop {
 public:
  // It takes the drops of i_window, which must outlive it, and so must i_pool:
  // the disk is asked there which paths are folders.
  DesktopDrop(ui::Window& o_window, ports::Executor& i_pool,
              std::function<void(logcat::AppMsg)> i_send,
              std::function<void()> i_showFilesTab);
  DesktopDrop(const DesktopDrop&) = delete;
  DesktopDrop& operator=(const DesktopDrop&) = delete;
  ~DesktopDrop();

  // See LogDrop::draw.
  void draw(const std::optional<logcat::DropZone>& i_zone,
            const ui::Look& i_look) {
    m_drop.draw(i_zone, i_look);
  }

  // Tells the folders from the files. What cannot be read counts as a file,
  // whose load then says why. It waits for the disk.
  static logcat::DroppedItems sorted(
      std::vector<std::filesystem::path> i_paths);

 private:
  ui::Window& m_window;
  apps::LogDrop m_drop;
};

}  // namespace iv::desktop
