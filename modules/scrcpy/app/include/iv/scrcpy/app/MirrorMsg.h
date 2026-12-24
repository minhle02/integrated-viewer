#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <variant>

#include "iv/base/ByteSource.h"
#include "iv/ports/DeviceService.h"
#include "iv/scrcpy/api/MirrorEvent.h"
#include "iv/scrcpy/api/MirrorPush.h"
#include "iv/scrcpy/api/MirrorStream.h"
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
// From a plugin. Fingers are from 0 to 9; x and y are from 0 to 1 of the
// picture. They need a mirror that runs, and do not need the keyboard on.
struct PluginKey {
  KeyAction action = KEY_ACTION_DOWN;
  uint32_t code = 0U;
};
struct PluginTouch {
  TouchAction action = TOUCH_ACTION_DOWN;
  float x = 0.0F;
  float y = 0.0F;
  uint64_t pointer = 0U;  // the plugin's slot × 10 + its finger
};
struct PluginText {
  std::string utf8;
};
struct PluginShell {
  std::string command;
};
// A command whose output the plugin wants. The ticket is the plugin device's
// own: the answer comes with it. The command may run for time.
struct PluginExec {
  uint64_t ticket = 0U;
  std::string command;
  std::chrono::milliseconds time{500};
};
// A stream that a plugin opens: a process or a socket of the device. It needs
// a mirror that runs: with none, the stream ends at once with no device.
struct PluginOpenStream {
  std::shared_ptr<MirrorStream> stream;
  StreamTarget target;
};
// A copy of a plugin's file to the device. It needs a mirror that runs: with
// none, it ends at once with no device.
struct PluginPush {
  std::shared_ptr<MirrorPush> push;
  std::shared_ptr<const base::ByteSource> data;
  std::string path;
  uint32_t mode = 0U;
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
    std::variant<DeviceChosen, DisplayChosen, DisplaysAsked, StartPressed,
                 StopPressed, RetryPressed, KeyboardToggled, SwipeToggled,
                 Pointer, Wheel, Key, TextTyped, NavPressed, PanelToggled,
                 OverlayToggled, PluginKey, PluginTouch, PluginText,
                 PluginShell, PluginExec, PluginOpenStream, PluginPush,
                 DevicesChanged, FromMirror>;

}  // namespace iv::scrcpy
