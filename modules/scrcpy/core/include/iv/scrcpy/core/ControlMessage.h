#pragma once

#include <cstdint>
#include <string>
#include <variant>

namespace iv::scrcpy {

// What a touch does, as Android's MotionEvent numbers it.
enum TouchAction : uint8_t {
  TOUCH_ACTION_DOWN = 0,
  TOUCH_ACTION_UP,
  TOUCH_ACTION_MOVE,
  TOUCH_ACTION_MAX,
};

// What a key does, as Android's KeyEvent numbers it.
enum KeyAction : uint8_t {
  KEY_ACTION_DOWN = 0,
  KEY_ACTION_UP,
  KEY_ACTION_MAX,
};

// The pointer id of the generic finger, which the mouse uses (-2 as signed).
constexpr uint64_t POINTER_ID_GENERIC_FINGER = ~uint64_t{1};
// The pointer id of the first finger of a swipe of three fingers. The others
// are the next two ids.
constexpr uint64_t POINTER_ID_SWIPE = 100U;
// The pointer ids of the plugins start here: this plus the plugin's pointer.
constexpr uint64_t POINTER_ID_PLUGIN = 1000U;

// A finger on the screen. The point is in pixels of a video of the given size,
// which the server needs to place it. Never a mouse button, with the pressure
// of a press (1, and 0 for UP) and no buttons. The pointer id tells the
// fingers apart: the mouse uses the generic finger, a plugin uses 0 to 9, and
// a swipe of three fingers 100 to 102.
struct Touch {
  TouchAction action = TOUCH_ACTION_DOWN;
  uint32_t x = 0U;
  uint32_t y = 0U;
  uint32_t videoWidth = 0U;
  uint32_t videoHeight = 0U;
  uint64_t pointerId = POINTER_ID_GENERIC_FINGER;
};

// The wheel at a point. dx and dy are from -16 to 16, as scrcpy has them.
struct Scroll {
  uint32_t x = 0U;
  uint32_t y = 0U;
  uint32_t videoWidth = 0U;
  uint32_t videoHeight = 0U;
  float dx = 0.0F;
  float dy = 0.0F;
  uint32_t buttons = 0U;
};

// A key, by Android's key code and meta state.
struct InjectKeycode {
  KeyAction action = KEY_ACTION_DOWN;
  uint32_t keycode = 0U;
  uint32_t repeat = 0U;
  uint32_t meta = 0U;
};

// Typed text, in UTF-8. The server takes at most 300 bytes of it.
struct InjectText {
  std::string utf8;
};

// Back, or turns the screen on if it is off.
struct BackOrScreenOn {
  KeyAction action = KEY_ACTION_DOWN;
};

using ControlMessage =
    std::variant<Touch, Scroll, InjectKeycode, InjectText, BackOrScreenOn>;

}  // namespace iv::scrcpy
