#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/adb/ShellPacket.h"
#include "iv/adb/StreamUpdate.h"
#include "iv/io/Effect.h"
#include "iv/io/Reply.h"
#include "iv/mvu/Step.h"
#include "iv/ports/Reactor.h"
#include "iv/ports/ShellLink.h"
#include "iv/terminal/api/ShellEvent.h"
#include "iv/terminal/api/ShellRequest.h"
#include "iv/terminal/session/ShellTimes.h"

namespace iv::terminal {

// From the app. Each is a call of the Shell port.
struct ShellStart {
  ShellRequest request;
};
struct ShellStop {};
struct ShellWrite {
  std::string bytes;
};
struct ShellResize {
  uint16_t cols = 80U;
  uint16_t rows = 24U;
};
struct ShellRestartAdbd {
  std::string serial;
  ports::AdbdUser user = ports::ADBD_USER_ROOT;
  uint64_t ticket = 0U;
};
// From the feed: it holds its limit, or it has room again.
struct ShellFeedFull {};
struct ShellFeedRoom {};

using ShellMsg = std::variant<ports::IoEvent, io::TimerFired, ShellStart,
                              ShellStop, ShellWrite, ShellResize,
                              ShellRestartAdbd, ShellFeedFull, ShellFeedRoom>;

// What the shell wrote, for the feed.
struct ShellOutput {
  uint64_t ticket = 0U;
  std::vector<std::byte> bytes;
};

using ShellNews = std::variant<ShellEvent, ShellOutput>;

// Where the shell is.
enum ShellStage : uint8_t {
  SHELL_STAGE_IDLE = 0,  // no shell
  SHELL_STAGE_FEATURES,  // asks the adb server what the device can do
  SHELL_STAGE_OPENING,   // asks for the shell
  SHELL_STAGE_OPEN,
  SHELL_STAGE_MAX,
};

// Where the restart of the adb daemon is.
enum AdbdPhase : uint8_t {
  ADBD_PHASE_IDLE = 0,
  ADBD_PHASE_ASKING,   // asks the daemon to restart, and reads its answer
  ADBD_PHASE_LEAVING,  // waits for the device to go
  ADBD_PHASE_COMING,   // waits for the device to come back
  ADBD_PHASE_MAX,
};

struct ShellState {
  io::Reply<ShellMsg> self;  // for tasks: the shell gives none yet
  ShellTimes times;

  // The shell.
  ShellStage stage = SHELL_STAGE_IDLE;
  ShellRequest request;
  adb::StreamState stream;  // of the features, then of the shell
  std::string features;     // the answer, while it comes
  adb::ShellPacketReader packets;
  std::string input;  // keys that wait for the shell to open
  std::optional<std::pair<uint16_t, uint16_t>> size;  // waits for the gap
  bool sizeWaits = false;  // the timer of the gap runs
  bool feedFull = false;
  bool paused = false;  // the shell is not read

  // "id -u", once the shell is open.
  bool userOpen = false;
  adb::StreamState userStream;
  std::string userText;

  // The restarts of the adb daemon, one at a time.
  std::deque<ShellRestartAdbd> jobs;  // the first one runs
  AdbdPhase adbd = ADBD_PHASE_IDLE;
  adb::StreamState adbdStream;
  std::string adbdText;
};

// One shell of a device, with shell protocol 2 on a pty, and the restarts of
// the device's adb daemon, all on the device loop.
//
// A start asks the adb server for the features of the device, then opens the
// shell, then runs "id -u" beside it. A new start ends the shell before it. The
// keys that come before the shell is open wait for it. The sizes go at most
// every resizeGap, the last one last. When the feed is full, the shell is not
// read until it has room.
//
// A restart asks the daemon. If it restarts, the device goes, and then comes
// back.
class ShellUpdate {
 public:
  using State = ShellState;
  using Msg = ShellMsg;
  using Event = ShellNews;
  using Out = std::variant<io::Effect, Event>;

  // The channels.
  static constexpr uint32_t CHANNEL_FEATURES = 1U;
  static constexpr uint32_t CHANNEL_SHELL = 2U;
  static constexpr uint32_t CHANNEL_USER = 3U;
  static constexpr uint32_t CHANNEL_ADBD = 4U;
  static constexpr uint32_t CHANNEL_WAIT = 5U;
  // The timers.
  static constexpr uint32_t TIMER_REPLY = 1U;  // the shell opens
  static constexpr uint32_t TIMER_RESIZE = 2U;
  static constexpr uint32_t TIMER_USER = 3U;
  static constexpr uint32_t TIMER_ADBD = 4U;

  // The terminal type of the shell.
  static constexpr const char* TERM = "xterm-256color";

  static State initial(io::Reply<Msg> i_self, const ShellTimes& i_times);

  static mvu::Step<State, Out> apply(State i_state, Msg&& i_msg);
};

}  // namespace iv::terminal
