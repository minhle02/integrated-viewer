#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>

#include "iv/base/Error.h"
#include "iv/io/Effect.h"
#include "iv/io/Reply.h"
#include "iv/mvu/Step.h"
#include "iv/ports/Reactor.h"
#include "iv/scrcpy/api/MirrorEvent.h"
#include "iv/scrcpy/api/MirrorRequest.h"
#include "iv/scrcpy/core/ControlMessage.h"
#include "iv/scrcpy/mirror/DecodeQueue.h"

namespace iv::scrcpy {

// How long the helper of the mirror source has for an answer.
struct SharedMirrorLimits {
  // These hold also the time until there is a helper: the plugin may still
  // connect.
  std::chrono::milliseconds start{15000};
  std::chrono::milliseconds list{10000};
  // How often a helper is looked for.
  std::chrono::milliseconds retryPause{250};
};

// The calls of SharedMirror.

struct SharedStart {
  MirrorRequest request;
};

struct SharedStop {};

struct SharedControl {
  ControlMessage message;
};

struct SharedListDisplays {
  std::string serial;
  uint64_t ticket = 0U;
};

// A DecodeTask ended, and gives the decoder back.
struct SharedDecoded {
  uint32_t run = 0U;
  std::optional<base::Error> error;
};

using SharedMirrorMsg =
    std::variant<ports::IoEvent, io::TimerFired, SharedStart, SharedStop,
                 SharedControl, SharedListDisplays, SharedDecoded>;

// What a channel to the helper is for, until it ends. Its channel and its timer
// of the limit have the number, and the timer of the next try has the one
// after it.
struct SharedWork {
  uint32_t number = 0U;
  bool opened = false;
  std::string lastTry;  // why there was no helper
};

// One run of the mirror, from its start to Stopped.
struct SharedRun {
  SharedWork work;
  MirrorRequest request;
  bool started = false;
  uint32_t width = 0U;
  uint32_t height = 0U;
  std::string codec;  // of the last key frame that had an SPS
};

struct SharedListing {
  SharedWork work;
  std::string serial;
  uint64_t ticket = 0U;
};

struct SharedMirrorState {
  io::Reply<SharedMirrorMsg> self;  // for the tasks
  SharedMirrorLimits limits;
  DecodeQueue video;
  std::optional<SharedRun> run;
  std::optional<SharedListing> listing;
  uint32_t nextNumber = 1U;
};

// One mirror that a backend shares, on the device loop. It reaches the backend
// through the helper of the mirror source, with a channel for each mirror and
// for each list of displays (see ports::HelperService).
class SharedMirrorUpdate {
 public:
  using State = SharedMirrorState;
  using Msg = SharedMirrorMsg;
  using Event = MirrorEvent;
  using Out = std::variant<io::Effect, Event>;

  // The numbers that a SharedWork takes.
  static constexpr uint32_t WORK_NUMBERS = 2U;

  // i_decoder may be null: a start then fails.
  static State initial(io::Reply<Msg> i_self, ports::VideoSink* i_decoder,
                       const SharedMirrorLimits& i_limits);

  static mvu::Step<State, Out> apply(State i_state, Msg&& i_msg);
};

}  // namespace iv::scrcpy
