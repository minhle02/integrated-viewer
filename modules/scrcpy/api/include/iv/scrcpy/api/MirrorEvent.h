#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/scrcpy/core/DisplayList.h"

namespace iv::scrcpy {

// The steps of a start that take time.
enum MirrorStep : uint8_t {
  MIRROR_STEP_PUSHING = 0,  // the server file is copied to the device
  MIRROR_STEP_STARTING,     // the server starts, and the channels connect
  MIRROR_STEP_MAX,
};

// Every event has the ticket of the request that it is about, so that the news
// of a mirror that has ended is told apart from that of the next.

struct PhaseChanged {
  uint64_t ticket = 0U;
  MirrorStep step = MIRROR_STEP_PUSHING;
};

// The channels are connected.
struct Started {
  uint64_t ticket = 0U;
  std::string deviceName;
  uint32_t width = 0U;
  uint32_t height = 0U;
};

// The pictures have a new size, from the next packet on.
struct VideoSized {
  uint64_t ticket = 0U;
  uint32_t width = 0U;
  uint32_t height = 0U;
};

// The mirror is over. The last event of every mirror, and the only one if it
// never started.
struct Stopped {
  uint64_t ticket = 0U;
  std::optional<base::Error> error;  // why, if it was not asked to stop
};

struct DisplaysListed {
  uint64_t ticket = 0U;
  std::vector<Display> displays;
  std::optional<base::Error> error;
};

// How a shell command that is run to be read ended.
enum ShellStatus : uint8_t {
  SHELL_STATUS_OK = 0,
  SHELL_STATUS_TIMEOUT,    // it did not end in time
  SHELL_STATUS_NO_DEVICE,  // the app had no device to give it to: never from
                           // the service
  SHELL_STATUS_FAILED,     // it did not start, or its connection broke
  SHELL_STATUS_MAX,
};

// The answer to Mirror::exec. Its ticket is the one that the call was given,
// not the ticket of a mirror: it is about no mirror.
struct ShellDone {
  uint64_t ticket = 0U;
  ShellStatus status = SHELL_STATUS_OK;
  std::string output;  // what the command wrote, if OK
};

using MirrorEvent = std::variant<PhaseChanged, Started, VideoSized, Stopped,
                                 DisplaysListed, ShellDone>;

}  // namespace iv::scrcpy
