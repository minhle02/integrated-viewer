#pragma once

#include <cstdint>
#include <string>
#include <variant>

#include "iv/ports/DeviceService.h"
#include "iv/scrcpy/api/MirrorEvent.h"
#include "iv/scrcpy/core/ControlMessage.h"

namespace iv::scrcpy {

// From the view.
struct DeviceChosen {
  std::string serial;
};
struct DisplayChosen {
  uint32_t id = 0U;
};
// Read the list of displays of the device picked again, as a display may come
// later than the device. The display picked stays.
struct DisplaysAsked {};
struct StartPressed {};
struct StopPressed {};
// Try again to reach the devices.
struct RetryPressed {};
struct KeyboardToggled {};
// The button of the swipe of three fingers: the next drag on the picture is
// one, or, if it was asked for, it is not.
struct SwipeToggled {};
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
struct PanelToggled {};
// The overlay button: the drawing of the plugins shows or hides.
struct OverlayToggled {};
// From a plugin, through the scrcpyChannel of this mirror. x and y are display
// pixels. They need a mirror that runs, and do not need the keyboard on.
struct PluginKey {
  KeyAction action = KEY_ACTION_DOWN;
  uint32_t code = 0U;
};
struct PluginTouch {
  TouchAction action = TOUCH_ACTION_DOWN;
  float x = 0.0F;
  float y = 0.0F;
  uint64_t pointer = 0U;  // the plugin's number × 10 + its finger
};
struct PluginText {
  std::string utf8;
};
struct TextTyped {
  std::string utf8;
};

// From the sources.
struct DevicesChanged {
  ports::DeviceSnapshot snapshot;
};
struct FromMirror {
  MirrorEvent event;
};

using MirrorMsg =
    std::variant<DeviceChosen, DisplayChosen, DisplaysAsked, StartPressed,
                 StopPressed, RetryPressed, KeyboardToggled, SwipeToggled,
                 Pointer, Wheel, Key, TextTyped, PanelToggled, OverlayToggled,
                 PluginKey, PluginTouch, PluginText, DevicesChanged,
                 FromMirror>;

}  // namespace iv::scrcpy
