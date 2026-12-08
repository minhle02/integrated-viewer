#pragma once

#include <cstddef>
#include <expected>
#include <span>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/api/Event.h"
#include "iv/logcat/api/Request.h"
#include "iv/logcat/api/RequestError.h"

namespace iv::logcat {

// The bytes of the messages between an app and an engine at the other end of
// a connection: FlatBuffers of schema/logcat.fbs. Any thread may call it.
//
// Decoding verifies the bytes first. Bytes that are not a message of the kind
// asked for, such as ones cut short or changed on the way, or that hold a
// value this side does not know, are an error, never a crash.
class Wire {
 public:
  static std::vector<std::byte> encode(const Request& i_request);
  static std::expected<Request, base::Error> decodeRequest(
      std::span<const std::byte> i_bytes);

  // The events of one batch, in order. A batch may be empty.
  static std::vector<std::byte> encode(std::span<const Event> i_events);
  static std::expected<std::vector<Event>, base::Error> decodeEvents(
      std::span<const std::byte> i_bytes);

  static std::vector<std::byte> encode(const RequestError& i_error);
  static std::expected<RequestError, base::Error> decodeRequestError(
      std::span<const std::byte> i_bytes);
};

}  // namespace iv::logcat
