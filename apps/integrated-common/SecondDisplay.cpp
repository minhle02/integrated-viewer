#include "SecondDisplay.h"

namespace iv::apps {

void SecondDisplay::run(const scrcpy::MirrorState& i_first,
                        const scrcpy::MirrorState& i_second,
                        const mvu::Dispatch<scrcpy::MirrorMsg>& i_dispatch) {
  if (i_second.displayId.has_value() || i_second.displays.empty()) {
    return;
  }
  for (const scrcpy::Display& display : i_second.displays) {
    if (display.id != i_first.displayId) {
      i_dispatch.send(scrcpy::DisplayChosen{display.id});
      return;
    }
  }
}

}  // namespace iv::apps
