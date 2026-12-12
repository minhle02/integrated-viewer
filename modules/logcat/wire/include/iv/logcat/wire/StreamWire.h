#pragma once

#include <cstddef>
#include <expected>
#include <span>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/api/Streamer.h"

namespace iv::logcat {

// What passes between an app and a Streamer at the other end of a connection,
// as one type: the requests go to the streamer, the events come from it.
using StreamMessage = std::variant<StreamRequest, StreamEvent>;

// The bytes of the messages of a Streamer: FlatBuffers of schema/stream.fbs.
// Any thread may call it.
//
// Decoding verifies the bytes first. Bytes that are not a message, such as ones
// cut short or changed on the way, or that hold a value this side does not
// know, are an error, never a crash.
class StreamWire {
 public:
  static std::vector<std::byte> encode(const StreamRequest& i_request);
  static std::vector<std::byte> encode(const StreamEvent& i_event);

  // A request of the app, or an event of the streamer: which, the variant says.
  static std::expected<StreamMessage, base::Error> decode(
      std::span<const std::byte> i_bytes);
};

}  // namespace iv::logcat
