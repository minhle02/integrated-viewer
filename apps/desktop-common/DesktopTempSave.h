#pragma once

#include "PluginTempFiles.h"
#include "WindowTask.h"
#include "iv/ports/Executor.h"
#include "iv/ui/Window.h"

namespace iv::desktop {

// How the temporary files of the plugins are saved: the save dialog of the
// system, then a joined copy, which the pool makes.
class DesktopTempSave {
 public:
  // The window and the pool must outlive the function.
  static apps::PluginTempFiles::Save make(ui::Window& i_window,
                                          ports::Executor& i_pool,
                                          apps::WindowTask::Post i_post);
};

}  // namespace iv::desktop
