#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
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

namespace iv::device {

// The first listener came: the watch starts.
struct WatchDevices {};
// The user asks to try again now, and to start the server if needed.
struct RetryDevices {};

using DeviceWatchMsg =
    std::variant<ports::IoEvent, io::TimerFired, WatchDevices, RetryDevices>;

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
  // The program that starts the server. None: there is nothing to start,
  // such as when a web host runs the server.
  std::optional<ports::Process> starter;

  DeviceWatchPhase phase = DEVICE_WATCH_PHASE_IDLE;
  adb::StreamState stream;
  adb::DeviceListDecoder decoder;
  bool mayStart = true;  // this try may start the server
  bool retryAsked = false;
  bool listed = false;                 // this connection gave a list
  std::chrono::milliseconds pause{0};  // the wait after the next failure
  std::string startOutput;  // the last words of the start, for its error
};

// Follows "host:track-devices" on one channel of the loop, and tells of each
// list of devices as news. When the server cannot be reached, it starts the
// server with a process channel, on the first try and when the user asks
// again. After a failure it waits, longer each time, and tries again.
class DeviceWatchUpdate {
 public:
  using State = DeviceWatchState;
  using Msg = DeviceWatchMsg;
  using Event = ports::DeviceSnapshot;
  using Out = std::variant<io::Effect, Event>;

  // The channels, and the timers.
  static constexpr uint32_t CHANNEL = 1U;        // to the server
  static constexpr uint32_t START_CHANNEL = 2U;  // the process that starts it
  static constexpr uint32_t PAUSE_TIMER = 1U;    // until the next try
  static constexpr uint32_t REPLY_TIMER = 2U;    // for the server's answer
  static constexpr uint32_t START_TIMER = 3U;    // for the start to end
  // The last words of the start that its error keeps.
  static constexpr size_t MOST_START_OUTPUT = 512U;

  static State initial(io::Reply<Msg> i_self, const AdbTimes& i_times,
                       std::optional<ports::Process> i_starter);

  static mvu::Step<State, Out> apply(State i_state, Msg&& i_msg);
};

}  // namespace iv::device
