#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>

#include "iv/base/Error.h"

namespace iv::terminal {

// Every event has the ticket of the request that it is about, so that the news
// of a shell that has ended is told apart from that of the next.

// The shell is open: its prompt follows through the feed.
struct Started {
  uint64_t ticket = 0U;
};

// Who the shell is: from "id -u", run once after each start.
struct UserKnown {
  uint64_t ticket = 0U;
  bool isRoot = false;
};

// The shell is over. The last event of every shell, and the only one if it
// never started. Neither field is set if the shell was asked to stop.
struct Ended {
  uint64_t ticket = 0U;
  std::optional<uint8_t> exitCode;   // the shell exited
  std::optional<base::Error> error;  // why it ended, if it did not exit
};

// The daemon's answer to a request for root or unroot.
struct AdbdAnswer {
  uint64_t ticket = 0U;
  std::string text;
  bool restarting = false;  // the daemon goes away and comes back
};

// The daemon came back, or why it did not. The last event of a restart.
struct AdbdBack {
  uint64_t ticket = 0U;
  std::optional<base::Error> error;
};

using ShellEvent =
    std::variant<Started, UserKnown, Ended, AdbdAnswer, AdbdBack>;

}  // namespace iv::terminal
