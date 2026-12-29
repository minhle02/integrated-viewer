#pragma once

#include <cstdint>
#include <optional>

namespace iv::plugin {

// A function of the plugin. The number is the plugin's own: only its Lua state
// knows what it is.
struct FunctionRef {
  int32_t id = 0;
};

// What a button or a part of a knob does: onPressed runs when the mouse goes
// down on it, and onReleased when the mouse goes up. Each one is optional.
struct Action {
  std::optional<FunctionRef> pressed;
  std::optional<FunctionRef> released;
};

// The eight directions of a nudge, clockwise from the top.
enum Direction : uint8_t {
  DIRECTION_UP = 0,
  DIRECTION_UP_RIGHT,
  DIRECTION_RIGHT,
  DIRECTION_DOWN_RIGHT,
  DIRECTION_DOWN,
  DIRECTION_DOWN_LEFT,
  DIRECTION_LEFT,
  DIRECTION_UP_LEFT,
  DIRECTION_MAX,
};

// What a call of a function says to it.
enum CallKind : uint8_t {
  CALL_KIND_PLAIN = 0,  // f(): onPressed and onReleased
  CALL_KIND_DIRECTION,  // f(direction): the same, for a nudge
  CALL_KIND_VALUE,      // f(value): onChanged of a slider
  CALL_KIND_MAX,
};

struct CallArgs {
  CallKind kind = CALL_KIND_PLAIN;
  Direction direction = DIRECTION_UP;
  double value = 0.0;  // of a slider
  bool whole = false;  // the value goes to Lua as an integer
};

}  // namespace iv::plugin
