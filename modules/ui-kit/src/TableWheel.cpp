#include "iv/ui/TableWheel.h"

#include <cmath>

#include "iv/ui/Tokens.h"

namespace iv::ui {
namespace {

// Rows for one notch of a mouse wheel.
constexpr double NOTCH_ROWS = 3.0;
// A trackpad's unit is 10 logical units of finger movement: this follows the
// fingers exactly.
constexpr double TRACKPAD_ROWS = 10.0 / ROW_HEIGHT;
// A pause longer than this ends a gesture, in seconds.
constexpr double GESTURE_GAP = 0.3;
constexpr double WHOLE_SLACK = 1e-3;

}  // namespace

double TableWheel::rows(const WheelMove& i_move, WheelState& o_state) {
  const double wheel = static_cast<double>(i_move.amount);
  const bool fraction = std::abs(wheel - std::round(wheel)) > WHOLE_SLACK;
  const bool trackpad =
      fraction || i_move.time - o_state.lastFine <= GESTURE_GAP;
  if (trackpad) {
    o_state.lastFine = i_move.time;
  }
  return -wheel * (trackpad ? TRACKPAD_ROWS : NOTCH_ROWS);
}

}  // namespace iv::ui
