#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "iv/base/ByteSource.h"
#include "iv/plugin/core/ConfigAccess.h"
#include "iv/plugin/core/DeviceStream.h"
#include "iv/plugin/core/LogAccess.h"
#include "iv/plugin/core/LogSources.h"
#include "iv/plugin/core/SystemAccess.h"
#include "iv/plugin/core/TempFiles.h"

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

// The display of a mirror as the plugins see it: its size in display pixels, as
// the picture is turned now. 0: no picture.
struct ScreenInfo {
  uint32_t width = 0U;
  uint32_t height = 0U;

  bool operator==(const ScreenInfo&) const = default;
};

// The mirrors of a window. The global scrcpyChannel is of the first. Each has
// its overlay: firstMirrorWindowsOverlay and secondMirrorWindowsOverlay.
enum MirrorSlot : uint8_t {
  MIRROR_SLOT_FIRST = 0,
  MIRROR_SLOT_SECOND,
  MIRROR_SLOT_MAX,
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

// How a command of adbDeviceChannel.exec ended.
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

// The device of the window, over ADB, by the serial of the device bar. No
// mirror needs to run. Calls come on the UI thread and return at once; answers
// come in a later frame. A call with no device gets "no device", or is dropped.
class AdbDeviceChannel {
 public:
  AdbDeviceChannel() = default;
  AdbDeviceChannel(const AdbDeviceChannel&) = delete;
  AdbDeviceChannel& operator=(const AdbDeviceChannel&) = delete;
  virtual ~AdbDeviceChannel() = default;

  // A device is chosen in the device bar.
  virtual bool ready() const = 0;

  // Runs a command in the order of the calls. Its output is only logged.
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
  virtual std::shared_ptr<DeviceStream> openTunnel(std::string i_address) = 0;

  // Copies the bytes of i_data to i_path on the device, as a file with the
  // permissions i_mode, such as 0644. Does not wait: the job ends in a later
  // frame, after the copies before it.
  virtual std::shared_ptr<DeviceJob> push(
      std::shared_ptr<const base::ByteSource> i_data, std::string i_path,
      uint32_t i_mode) = 0;
};

// Input through the control socket of one mirror. Calls come on the UI thread
// and return at once. A call while the mirror does not run is dropped.
class ScrcpyChannel {
 public:
  ScrcpyChannel() = default;
  ScrcpyChannel(const ScrcpyChannel&) = delete;
  ScrcpyChannel& operator=(const ScrcpyChannel&) = delete;
  virtual ~ScrcpyChannel() = default;

  // The mirror runs.
  virtual bool ready() const = 0;
  // The display of the mirror. 0 while there is no picture.
  virtual ScreenInfo display() const = 0;

  virtual void key(KeyAction i_action, uint32_t i_code) = 0;
  // i_x and i_y are display pixels. i_pointer is the plugin's number ×
  // FINGER_COUNT + its finger, so that two plugins have other fingers.
  virtual void touch(TouchAction i_action, float i_x, float i_y,
                     uint64_t i_pointer) = 0;
  virtual void text(std::string i_utf8) = 0;
};

// The channels of a window, as the host gives them to its plugins. A null one:
// its calls get "no device", or are dropped.
struct PluginChannels {
  AdbDeviceChannel* adb = nullptr;
  std::array<ScrcpyChannel*, MIRROR_SLOT_MAX> scrcpy{};
  // The log of the window. Null: its scans get "no log".
  LogAccess* log = nullptr;
  // The configuration of the app, and the file chooser. Null: their calls get
  // a reason.
  ConfigAccess* config = nullptr;
  FilePicker* files = nullptr;
  // The temporary files of the plugins. Null: the calls get a reason.
  TempFiles* temp = nullptr;
  // The sources of logs that plugins add. Null: addSource gets a reason.
  LogSources* sources = nullptr;
  // The browser and the save dialog of the system. Null: the calls get a
  // reason.
  SystemAccess* system = nullptr;
};

}  // namespace iv::plugin
