#pragma once

#include "iv/logcat/app/files/FilesMsg.h"
#include "iv/logcat/app/files/FilesState.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

// The open files, and the dialog that puts chosen ones in order.
class FilesPanel {
 public:
  // How high the panel wants to be.
  static float height(const FilesState& i_state);

  static void draw(const FilesState& i_state, const ui::Look& i_look,
                   const mvu::Dispatch<FilesMsg>& i_dispatch);

  // Call every frame, outside the panels.
  static void drawOrdering(const FilesState& i_state, const ui::Look& i_look,
                           const mvu::Dispatch<FilesMsg>& i_dispatch);
};

}  // namespace iv::logcat
