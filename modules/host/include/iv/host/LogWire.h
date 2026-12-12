#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <vector>

#include "iv/base/Error.h"

namespace iv::host {

// A line of the log of the process that holds the engines.
struct LogRecord {
  uint8_t severity = 0U;  // an IV_LOG_LEVEL_* of iv/base/Log.h, but not NONE
  uint64_t timeMs = 0U;   // since 1970, UTC
  std::string text;       // "[file:line][function] message", UTF-8
  uint32_t dropped = 0U;  // records lost just before this one
};

// The bytes of a LogRecord: FlatBuffers of schema/log.fbs. Decoding verifies
// the bytes first: bytes that are not a record, or hold a severity this side
// does not know, are an error, never a crash.
class LogWire {
 public:
  static std::vector<std::byte> encode(const LogRecord& i_record);
  static std::expected<LogRecord, base::Error> decode(
      std::span<const std::byte> i_bytes);
};

}  // namespace iv::host
