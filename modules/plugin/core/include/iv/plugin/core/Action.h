#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>

namespace iv::plugin {

// A function of the plugin. The number is the plugin's own: only its Lua state
// knows what it is.
struct FunctionRef {
  int32_t id = 0;
};

// The short form { key = "NAME" }: down on press, up on release.
struct KeyForm {
  uint32_t code = 0U;
};

// The short form { shell = "command" }: the command runs on press.
struct ShellForm {
  std::string command;
};

// The form { onPressed = f, onReleased = g }: f runs on press and g on release.
// Each one is optional. A function that has no flag in its arguments: its
// plugin knows which one it is.
struct PressedForm {
  std::optional<FunctionRef> pressed;
  std::optional<FunctionRef> released;
};

// What a part does. Nothing is the first alternative.
using Action = std::variant<std::monostate, KeyForm, ShellForm, FunctionRef,
                            PressedForm>;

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

// What a call of a function action says to it.
enum CallKind : uint8_t {
  CALL_KIND_PRESS = 0,  // f(dev, true)
  CALL_KIND_RELEASE,    // f(dev, false)
  CALL_KIND_ROTATE,     // f(dev, steps)
  CALL_KIND_NUDGE,      // f(dev, direction, pressed)
  CALL_KIND_PLAIN,      // f(dev): onPressed and onReleased of a part
  CALL_KIND_DIRECTION,  // f(dev, direction): the same, for a nudge
  CALL_KIND_VALUE,      // f(dev, value): onChanged of a slider
  CALL_KIND_MAX,
};

struct CallArgs {
  CallKind kind = CALL_KIND_PRESS;
  int32_t steps = 0;  // +1 clockwise, -1 counter-clockwise
  Direction direction = DIRECTION_UP;
  bool pressed = false;
  double value = 0.0;  // of a slider
  bool whole = false;  // the value goes to Lua as an integer
};

}  // namespace iv::plugin
