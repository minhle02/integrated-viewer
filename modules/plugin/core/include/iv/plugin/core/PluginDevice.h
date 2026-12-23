#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "iv/base/ByteSource.h"
#include "iv/plugin/core/DeviceStream.h"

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

// The display as the plugins see it: its size in display pixels, as the
// picture is turned now. 0: no picture.
struct ScreenInfo {
  uint32_t width = 0U;
  uint32_t height = 0U;

  bool operator==(const ScreenInfo&) const = default;
};

// What the app tells the plugins in each frame.
struct TickInput {
  bool ready = false;  // a mirror runs
  ScreenInfo display;
};

enum JobStatus : uint8_t {
  JOB_STATUS_RUNNING = 0,  // it waits for its turn, or runs
  JOB_STATUS_OK,
  JOB_STATUS_NO_DEVICE,
  JOB_STATUS_FAILED,
  JOB_STATUS_MAX,
};

// A job of the device that ends once, such as a copy of a file. Used on the UI
// thread.
class DeviceJob {
 public:
  DeviceJob() = default;
  DeviceJob(const DeviceJob&) = delete;
  DeviceJob& operator=(const DeviceJob&) = delete;
  virtual ~DeviceJob() = default;

  virtual JobStatus status() const = 0;
  // The device's reason for a failure.
  virtual std::string message() const = 0;
};

// How a command of dev.exec ended.
enum ExecStatus : uint8_t {
  EXEC_STATUS_OK = 0,
  EXEC_STATUS_TIMEOUT,    // it did not end within its time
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
  // i_x and i_y are from 0 to 1 of the screen. i_pointer is the plugin's
  // slot × FINGER_COUNT + its finger, so that two plugins have other fingers.
  virtual void touch(TouchAction i_action, float i_x, float i_y,
                     uint64_t i_pointer) = 0;
  virtual void text(std::string i_utf8) = 0;
  virtual void shell(std::string i_command) = 0;

  // The time of a command of exec, when the plugin gives none.
  static constexpr std::chrono::milliseconds EXEC_TIME{500};

  // Runs a command and keeps what it writes. Does not wait: it gives a ticket,
  // and the answer comes with that ticket in takeExecDone, in a later frame.
  // The command may run for i_time at the most, from when it starts to run.
  virtual uint64_t exec(std::string i_command,
                        std::chrono::milliseconds i_time) = 0;
  // The answers that came since the last call, oldest first.
  virtual std::vector<ExecDone> takeExecDone() = 0;

  // The most streams that are open at once, of all plugins.
  static constexpr size_t MOST_STREAMS = 16U;

  // Runs a command whose input and outputs stay open, apart from exec's.
  // Does not wait: the stream opens in a later frame, or ends. None: the
  // MOST_STREAMS are open.
  virtual std::shared_ptr<DeviceStream> spawn(std::string i_command) = 0;
  // A socket of the device: "tcp:<port>" or "localabstract:<name>", checked
  // by the caller. As spawn.
  virtual std::shared_ptr<DeviceStream> connect(std::string i_address) = 0;

  // Copies the bytes of i_data to i_path on the device, as a file with the
  // permissions i_mode, such as 0644. Does not wait: the job ends in a later
  // frame, after the copies before it.
  virtual std::shared_ptr<DeviceJob> push(
      std::shared_ptr<const base::ByteSource> i_data, std::string i_path,
      uint32_t i_mode) = 0;
};

}  // namespace iv::plugin
