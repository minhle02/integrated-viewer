#pragma once

#include "iv/config/app/ConfigMsg.h"
#include "iv/config/app/ConfigState.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::config {

// The export window, the import window and the staging window, as the mockup
// docs/ui-mockup/filter-sets shows them.
class ConfigView {
 public:
  // The window that is open, if one is. It is a modal dialog.
  static void draw(const ConfigState& i_state, const ui::Look& i_look,
                   const mvu::Dispatch<ConfigMsg>& i_dispatch);

  // A strip that says that a restart is necessary, in the current Dear ImGui
  // window. Nothing while no restart is.
  static void banner(const ConfigState& i_state, bool i_canReload,
                     const ui::Look& i_look,
                     const mvu::Dispatch<ConfigMsg>& i_dispatch);
};

}  // namespace iv::config
