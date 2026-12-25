#pragma once

#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <variant>
#include <vector>

#include "iv/adb/DeviceListDecoder.h"
#include "iv/adb/StreamUpdate.h"
#include "iv/base/Error.h"
#include "iv/device/AdbTimes.h"
#include "iv/io/Effect.h"
#include "iv/io/Reply.h"
#include "iv/mvu/Step.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/Reactor.h"
#include "iv/ports/ServerLauncher.h"

namespace iv::device {

// The first listener came: the watch starts.
struct WatchDevices {};
// The user asks to try again now, and to start the server if needed.
struct RetryDevices {};
// The start of the server ended. From its task.
struct ServerStarted {
  std::optional<base::Error> error;
};

using DeviceWatchMsg = std::variant<ports::IoEvent, io::TimerFired,
                                    WatchDevices, RetryDevices, ServerStarted>;

// What the watch does now.
enum DeviceWatchPhase : uint8_t {
  DEVICE_WATCH_PHASE_IDLE = 0,    // not asked to watch yet
  DEVICE_WATCH_PHASE_CONNECTING,  // until the server's first answer
  DEVICE_WATCH_PHASE_FOLLOWING,   // the lists come
  DEVICE_WATCH_PHASE_STARTING,    // the server is being started
  DEVICE_WATCH_PHASE_PAUSED,      // until the next try
  DEVICE_WATCH_PHASE_MAX,
};

struct DeviceWatchState {
  io::Reply<DeviceWatchMsg> self;
  AdbTimes times;
  // Null: there is nothing to start, such as when a web host runs the server.
  ports::ServerLauncher* launcher = nullptr;
  // Held while the server starts, so that it starts once at a time. Shared
  // with the other users of the launcher.
  std::mutex* startMutex = nullptr;

  DeviceWatchPhase phase = DEVICE_WATCH_PHASE_IDLE;
  adb::StreamState stream;
  adb::DeviceListDecoder decoder;
  bool mayStart = true;  // this try may start the server
  bool retryAsked = false;
  bool listed = false;                 // this connection gave a list
  std::chrono::milliseconds pause{0};  // the wait after the next failure
};

// Follows "host:track-devices" on one channel of the loop, and tells of each
// list of devices as news. When the server cannot be reached, it starts the
// server on the file worker, on the first try and when the user asks again.
// After a failure it waits, longer each time, and tries again.
class DeviceWatchUpdate {
 public:
  using State = DeviceWatchState;
  using Msg = DeviceWatchMsg;
  using Event = ports::DeviceSnapshot;
  using Out = std::variant<io::Effect, Event>;

  // The channel to the server, and the timers.
  static constexpr uint32_t CHANNEL = 1U;
  static constexpr uint32_t PAUSE_TIMER = 1U;  // until the next try
  static constexpr uint32_t REPLY_TIMER = 2U;  // for the server's answer

  static State initial(io::Reply<Msg> i_self, const AdbTimes& i_times,
                       ports::ServerLauncher* i_launcher,
                       std::mutex* i_startMutex);

  static mvu::Step<State, Out> apply(State i_state, Msg&& i_msg);
};

}  // namespace iv::device
