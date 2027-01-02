#pragma once

#include <vector>

#include "iv/scrcpy/core/ControlMessage.h"

namespace iv::scrcpy {

// The messages of the lines of inputs.jsonl, in the same order. Each way to
// give an input to a shared mirror must give these values.
class SampleInputs {
 public:
  static std::vector<ControlMessage> all() {
    return {
        Touch{TOUCH_ACTION_DOWN, 120U, 300U, 800U, 1336U},
        Touch{TOUCH_ACTION_MOVE, 121U, 301U, 800U, 1336U, POINTER_ID_SWIPE},
        Touch{TOUCH_ACTION_UP, 0U, 1335U, 800U, 1336U, POINTER_ID_PLUGIN + 3U},
        Scroll{5U, 6U, 800U, 1336U, -0.5F, 16.0F, 0U},
        InjectKeycode{KEY_ACTION_DOWN, 29U, 0U, 4096U},
        InjectKeycode{KEY_ACTION_UP, 29U, 0U, 0U},
        InjectText{"\xc3\xa9\xec\x95\x88 \"q\""},
        BackOrScreenOn{KEY_ACTION_DOWN},
        BackOrScreenOn{KEY_ACTION_UP},
    };
  }
};

}  // namespace iv::scrcpy
