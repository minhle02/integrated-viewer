#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "iv/adb/Handshake.h"
#include "iv/base/Error.h"

namespace iv::adb {

// Where a stream to the adb server is.
enum StreamPhase : uint8_t {
  STREAM_PHASE_OPENING = 0,  // its channel is not open yet
  STREAM_PHASE_SHAKING,      // the services are asked for
  STREAM_PHASE_OPEN,         // the last service's data flows
  STREAM_PHASE_ENDED,
  STREAM_PHASE_MAX,
};

// One stream to the adb server, from the handshake to its end: a part of the
// state of a feature of the loop, which owns the channel.
struct StreamState {
  Handshake handshake{{}};
  StreamPhase phase = STREAM_PHASE_OPENING;
  std::optional<base::Error> error;  // why it ended, if it failed
};

// What an event of the stream's channel means.
struct StreamStep {
  std::vector<std::byte> send;  // to write on the channel
  std::vector<std::byte> data;  // the service's data that came
  bool opened = false;          // the service is open from now
  bool ended = false;           // the stream ended now: close the channel
};

// Drives a Handshake from the events of a channel. It does no I/O: the feature
// that owns the channel writes what it gives, and closes the channel when the
// stream ends.
class StreamUpdate {
 public:
  // A stream that asks for i_services in order, such as
  // "host:transport:SERIAL" then "shell:ls".
  static StreamState start(std::vector<std::string> i_services);

  // The channel is open: the first request goes.
  static StreamStep opened(StreamState& o_state);

  // Bytes came: the handshake takes its part, and the rest is data.
  static StreamStep received(StreamState& o_state,
                             std::span<const std::byte> i_bytes);

  // The channel closed. Before the service opens, that is an error even if
  // the channel gives none.
  static StreamStep closed(StreamState& o_state,
                           std::optional<base::Error> i_error);

  // The owner ends the stream, and closes the channel itself.
  static void stop(StreamState& o_state);

  static bool isOpen(const StreamState& i_state);
};

}  // namespace iv::adb
