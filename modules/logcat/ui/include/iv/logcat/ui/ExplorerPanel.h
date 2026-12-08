#pragma once

#include "iv/logcat/app/explorer/ExplorerMsg.h"
#include "iv/logcat/app/explorer/ExplorerState.h"
#include "iv/logcat/app/save/SaveState.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

// The tree of the folders the user opened: the files in them can be ticked and
// opened, and a folder of caches deleted.
class ExplorerPanel {
 public:
  // The header and the tree, in the height there is. i_save says whether the
  // ticked files can be saved, and whether a save is under way.
  static void draw(const ExplorerState& i_state, const SaveState& i_save,
                   const ui::Look& i_look,
                   const mvu::Dispatch<ExplorerMsg>& i_dispatch);

  // Call every frame, outside the panels.
  static void drawDialogs(const ExplorerState& i_state, const ui::Look& i_look,
                          const mvu::Dispatch<ExplorerMsg>& i_dispatch);
};

}  // namespace iv::logcat
