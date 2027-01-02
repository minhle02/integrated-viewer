#pragma once

#include <functional>
#include <optional>

#include "LogDrop.h"
#include "iv/logcat/app/AppMsg.h"
#include "iv/logcat/ui/DropZone.h"
#include "iv/platform/BrowserFileDrop.h"
#include "iv/platform/PickedFiles.h"
#include "iv/ui/Look.h"

namespace iv::web {

// Files and folders of the system dropped on the log of a web page.
class WebDrop {
 public:
  // o_files is what the engine opens the user's files from. It must outlive
  // this object. i_wake makes the window draw.
  WebDrop(platform::PickedFiles& o_files,
          std::function<void(logcat::AppMsg)> i_send,
          std::function<void()> i_showFilesTab, std::function<void()> i_wake);

  // See LogDrop::draw.
  void draw(const std::optional<logcat::DropZone>& i_zone,
            const ui::Look& i_look) {
    m_drop.draw(i_zone, i_look);
  }

 private:
  apps::LogDrop m_drop;
  platform::BrowserFileDrop m_browser;
};

}  // namespace iv::web
