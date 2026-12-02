#pragma once

namespace iv::ui {

// What is remembered of earlier wheel movements.
struct WheelState {
  // When a movement with a fraction was last seen, in seconds.
  double lastFine = -1.0e9;
};

// One movement of a wheel or trackpad, as Dear ImGui reports it.
struct WheelMove {
  // Positive for up.
  float amount = 0.0F;
  // When, in seconds.
  double time = 0.0;
};

// How far a wheel or trackpad movement scrolls.
//
// Neither Dear ImGui nor SDL says which of the two sent a movement. On macOS a
// mouse wheel gives whole numbers, one a notch, and a trackpad gives the
// fingers' movement divided by 10, which mostly has a fraction. A gesture with
// a fraction in it is therefore a trackpad's, also where a value in it is
// whole.
class TableWheel {
 public:
  // The rows to scroll by, negative for up.
  static double rows(const WheelMove& i_move, WheelState& o_state);
};

}  // namespace iv::ui
