#pragma once

#include "ConfigWindow.h"
#include "WindowPlugins.h"
#include "iv/config/app/ConfigCatalog.h"
#include "iv/logcat/app/AppUpdate.h"
#include "iv/mvu/Runtime.h"
#include "iv/terminal/app/TerminalUpdate.h"
#include "iv/terminal/ui/QuickDialog.h"

namespace iv::apps {

// What a window of the integrated app adds to the export and import windows:
// its parts, with the terminal and the layout, and what the dialog of the
// quick commands asks for.
class IntegratedCatalog {
 public:
  // The plugins and the runtimes must outlive the catalog.
  static config::ConfigCatalog make(
      const WindowPlugins& i_plugins, mvu::Runtime<logcat::AppUpdate>& o_logcat,
      mvu::Runtime<terminal::TerminalUpdate>& o_terminal);

  static void asked(ConfigWindow& o_config, terminal::QuickTransfer i_transfer);
};

}  // namespace iv::apps
