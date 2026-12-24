#pragma once

#include <string>

#include "iv/integrated/app/IntegratedState.h"
#include "iv/scrcpy/app/MirrorState.h"

namespace iv::apps {

// What the dialog of a change of layout asks: it names the widgets that the
// change stops. A mirror is named by its display.
class LayoutQuestion {
 public:
  // i_first and i_second are the states of the two mirrors.
  static std::string of(integrated::WidgetSet i_stopping,
                        const scrcpy::MirrorState& i_first,
                        const scrcpy::MirrorState& i_second);
};

}  // namespace iv::apps
