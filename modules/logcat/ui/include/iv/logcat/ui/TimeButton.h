#pragma once

#include <cstdint>
#include <optional>

#include "iv/logcat/app/time/TimeMsg.h"
#include "iv/logcat/app/time/TimeState.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

// What the time button keeps between frames.
struct TimeMemory {
  // The lines there were, and when, as the days were last asked for.
  uint64_t lines = 0U;
  double askedAt = 0.0;
};

struct TimeButtonInput {
  const TimeState& time;
  uint64_t lineCount = 0U;  // of the log, before any filter
  // Whether the log shows no line, and will not by itself.
  bool isLogEmpty = false;
  // The width there is. In less than the whole button takes, only its icon
  // shows.
  float room = 0.0F;
};

// The time filter: a button with the limits in short, and a panel under it with
// the day and the time of each.
class TimeButton {
 public:
  // The seconds after which it needs a frame, if the days in the open panel are
  // to be asked for again. Continues at the cursor.
  static std::optional<double> draw(const TimeButtonInput& i_input,
                                    const ui::Look& i_look,
                                    TimeMemory& o_memory,
                                    const mvu::Dispatch<TimeMsg>& i_dispatch);

  // The width that draw() takes with this input.
  static float width(const TimeButtonInput& i_input, const ui::Look& i_look);
};

}  // namespace iv::logcat
