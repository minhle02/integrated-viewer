#pragma once

#include "iv/menubar/ui/MenuBarView.h"
#include "iv/plugin/host/PluginHost.h"

namespace iv::apps {

// The chip of the menu bar for where the ADB connections of a window go.
class RemoteChips {
 public:
  static menubar::RemoteChip of(const plugin::PluginHost& i_host);
};

}  // namespace iv::apps
