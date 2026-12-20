#pragma once

#include <cstdint>
#include <string>
#include <variant>

#include "iv/ports/DeviceService.h"
#include "iv/scrcpy/api/MirrorEvent.h"
#include "iv/scrcpy/core/ControlMessage.h"

namespace iv::scrcpy {

// The buttons of the device that the app has.
enum NavButton : uint8_t {
  NAV_BUTTON_BACK = 0,
  NAV_BUTTON_HOME,
  NAV_BUTTON_RECENTS,
  NAV_BUTTON_MAX,
};

// From the view.
struct DeviceChosen {
  std::string serial;
};
struct DisplayChosen {
  uint32_t id = 0U;
};
struct StartPressed {};
struct StopPressed {};
// Try again to reach the devices.
struct RetryPressed {};
struct KeyboardToggled {};
// The mouse, as a finger, in pixels of the video. DOWN only on the picture;
// MOVE and UP are kept on the picture.
struct Pointer {
  TouchAction action = TOUCH_ACTION_DOWN;
  uint32_t x = 0U;
  uint32_t y = 0U;
};
// The wheel at a point of the video.
struct Wheel {
  uint32_t x = 0U;
  uint32_t y = 0U;
  float dx = 0.0F;
  float dy = 0.0F;
};
// A key, by Android's key code and meta state.
struct Key {
  KeyAction action = KEY_ACTION_DOWN;
  uint32_t androidKeycode = 0U;
  uint32_t meta = 0U;
};
struct TextTyped {
  std::string utf8;
};
struct NavPressed {
  NavButton button = NAV_BUTTON_BACK;
};

// From the sources.
struct DevicesChanged {
  ports::DeviceSnapshot snapshot;
};
struct FromMirror {
  MirrorEvent event;
};

using MirrorMsg =
    std::variant<DeviceChosen, DisplayChosen, StartPressed, StopPressed,
                 RetryPressed, KeyboardToggled, Pointer, Wheel, Key, TextTyped,
                 NavPressed, DevicesChanged, FromMirror>;

}  // namespace iv::scrcpy
