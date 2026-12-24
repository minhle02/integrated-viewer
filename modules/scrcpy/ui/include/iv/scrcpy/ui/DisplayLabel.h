#pragma once

#include <string>

#include "iv/scrcpy/app/MirrorState.h"
#include "iv/scrcpy/core/DisplayList.h"

namespace iv::scrcpy {

// The words that name a display, as the views and the dialogs show them.
class DisplayLabel {
 public:
  // "Display 0 (1920x1200)". With no size known, just "Display 0".
  static std::string of(const Display& i_display);
  // The display of a mirror, as a dialog names it: "HWC display 1 (Display
  // 2)" when the device names the display, else "Display 2". Empty with no
  // display.
  static std::string ofMirror(const MirrorState& i_state);
};

}  // namespace iv::scrcpy
