#pragma once

#include "iv/logcat/app/stream/StreamState.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

// What the stream shown is written to, where the open files would be listed.
class StreamPanel {
 public:
  // How high the panel wants to be.
  static float height();

  static void draw(const StreamState& i_state, const ui::Look& i_look);
};

}  // namespace iv::logcat
