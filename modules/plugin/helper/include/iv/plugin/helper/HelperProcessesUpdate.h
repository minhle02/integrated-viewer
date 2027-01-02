#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/io/Effect.h"
#include "iv/mvu/Step.h"
#include "iv/ports/Reactor.h"

namespace iv::plugin {

// The messages to the processes of the helpers. Each helper has a number of
// its own, which is also the number of its channel.

// Starts the program. Its errors come apart, and its end ends its group.
struct HelperStart {
  uint32_t helper = 0U;
  ports::Process process;
};

// Bytes for the input of the helper, and whether the input ends after them.
struct HelperWrite {
  uint32_t helper = 0U;
  std::string bytes;
  bool inputEnds = false;
};

// The app's queue of the helper is full (stop reading), or has room again.
struct HelperFill {
  uint32_t helper = 0U;
  bool full = false;
};

// The app ended the helper: no news of it comes after this.
struct HelperClose {
  uint32_t helper = 0U;
};

// Where the channels to the adb server go. See ports::Reactor::useAdb.
struct HelperUseAdb {
  bool remote = false;
};

// The helper serves the remote adb server, once all that was given to write is
// written. See ports::Reactor::serveAdbFrom.
struct HelperServeAdb {
  uint32_t helper = 0U;
};

// The same for the mirrors. See ports::Reactor::serveMirrorsFrom.
struct HelperServeMirrors {
  uint32_t helper = 0U;
};
struct HelperDropMirrors {};

using HelperProcessesMsg =
    std::variant<ports::IoEvent, io::TimerFired, HelperStart, HelperWrite,
                 HelperFill, HelperClose, HelperUseAdb, HelperServeAdb,
                 HelperServeMirrors, HelperDropMirrors>;

// The news of the helpers.

struct HelperOpened {
  uint32_t helper = 0U;
};

struct HelperOutput {
  uint32_t helper = 0U;
  bool errors = false;  // of the error output
  std::vector<std::byte> bytes;
};

// What was given with HelperWrite is written: the next bytes may come.
struct HelperSent {
  uint32_t helper = 0U;
};

// The process ended, or did not start.
struct HelperEnded {
  uint32_t helper = 0U;
  std::optional<int32_t> exitCode;  // it ended by itself
  std::optional<std::string> error;
};

// What a helper that serves says: whether it reaches its source.
struct HelperAdbStatus {
  uint32_t helper = 0U;
  bool connected = false;
};

using HelperProcessesNews = std::variant<HelperOpened, HelperOutput, HelperSent,
                                         HelperEnded, HelperAdbStatus>;

// A helper that runs, or starts.
struct HelperWork {
  bool open = false;
  std::string input;  // waits for the channel to open, or for a write to end
  bool inputEnds = false;
  bool writing = false;  // a write is given, and not yet written
  // To serve once nothing waits to be written.
  bool serveAdb = false;
  bool serveMirrors = false;
};

struct HelperProcessesState {
  std::map<uint32_t, HelperWork> helpers;
};

// The processes of the plugins' helpers, on the loop. Each one has a process
// channel of the reactor: what the app writes goes to its input, and its
// output and its errors come back as news.
class HelperProcessesUpdate {
 public:
  using State = HelperProcessesState;
  using Msg = HelperProcessesMsg;
  using Event = HelperProcessesNews;
  using Out = std::variant<io::Effect, Event>;

  static mvu::Step<State, Out> apply(State i_state, Msg&& i_msg);
};

}  // namespace iv::plugin
