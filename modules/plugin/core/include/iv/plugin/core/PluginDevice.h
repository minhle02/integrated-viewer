#pragma once

#include <cstdint>
#include <string>

namespace iv::plugin {

enum KeyAction : uint8_t {
  KEY_ACTION_DOWN = 0,
  KEY_ACTION_UP,
  KEY_ACTION_MAX,
};

enum TouchAction : uint8_t {
  TOUCH_ACTION_DOWN = 0,
  TOUCH_ACTION_MOVE,
  TOUCH_ACTION_UP,
  TOUCH_ACTION_MAX,
};

// The most fingers that a plugin has: the fingers are 0 to 9.
constexpr uint32_t FINGER_COUNT = 10U;

// The device, as plugins see it. Calls come on the UI thread and must return at
// once. A call that has no device to go to is dropped.
class PluginDevice {
 public:
  PluginDevice() = default;
  PluginDevice(const PluginDevice&) = delete;
  PluginDevice& operator=(const PluginDevice&) = delete;
  virtual ~PluginDevice() = default;

  virtual void key(KeyAction i_action, uint32_t i_code) = 0;
  // i_x and i_y are from 0 to 1 of the screen. i_finger is from 0 to 9.
  virtual void touch(TouchAction i_action, float i_x, float i_y,
                     uint32_t i_finger) = 0;
  virtual void text(std::string i_utf8) = 0;
  virtual void shell(std::string i_command) = 0;
};

}  // namespace iv::plugin
