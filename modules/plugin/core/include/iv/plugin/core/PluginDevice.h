#pragma once

#include <cstdint>
#include <string>
#include <vector>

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

// How a command of dev.exec ended.
enum ExecStatus : uint8_t {
  EXEC_STATUS_OK = 0,
  EXEC_STATUS_TIMEOUT,    // it did not end in 500 ms
  EXEC_STATUS_NO_DEVICE,  // there was no device to run it
  EXEC_STATUS_FAILED,     // it did not start, or its connection broke
  EXEC_STATUS_MAX,
};

// The answer to a call of exec.
struct ExecDone {
  uint64_t ticket = 0U;
  ExecStatus status = EXEC_STATUS_OK;
  std::string output;  // what the command wrote, if OK
};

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

  // Runs a command and keeps what it writes. Does not wait: it gives a ticket,
  // and the answer comes with that ticket in takeExecDone, in a later frame. The
  // command may run for 500 ms at the most.
  virtual uint64_t exec(std::string i_command) = 0;
  // The answers that came since the last call, oldest first.
  virtual std::vector<ExecDone> takeExecDone() = 0;
};

}  // namespace iv::plugin
