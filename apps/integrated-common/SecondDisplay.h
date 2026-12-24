#pragma once

#include "iv/mvu/Dispatch.h"
#include "iv/scrcpy/app/MirrorMsg.h"
#include "iv/scrcpy/app/MirrorState.h"

namespace iv::apps {

// Gives the second mirror a display that the first mirror does not show,
// while the second mirror has none. With no such display, it gives none: the
// user can pick one, even the display of the first mirror.
class SecondDisplay {
 public:
  // Called in each frame, after the runtimes step. i_dispatch is that of the
  // second mirror.
  static void run(const scrcpy::MirrorState& i_first,
                  const scrcpy::MirrorState& i_second,
                  const mvu::Dispatch<scrcpy::MirrorMsg>& i_dispatch);
};

}  // namespace iv::apps
