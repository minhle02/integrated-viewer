#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace iv::host {

// What a frame carries. The values are on the wire: they never change, and a
// new kind takes the next one.
enum FrameKind : uint8_t {
  FRAME_KIND_ENGINE_MESSAGE = 0,        // a Message of logcat.fbs
  FRAME_KIND_VIRTUAL_FILE_MESSAGE = 1,  // a Message of virtual_files.fbs
  FRAME_KIND_LOG_MESSAGE = 2,     // a LogRecord of log.fbs; from the process
  FRAME_KIND_STREAM_MESSAGE = 3,  // a Message of stream.fbs
  FRAME_KIND_MAX,
};

// A message on a pipe: [u32 length, little-endian] [u8 kind] [payload]. The
// kind is as it came, so one this side does not know is still a frame.
struct Frame {
  uint8_t kind = FRAME_KIND_ENGINE_MESSAGE;
  std::vector<std::byte> payload;
};

constexpr size_t FRAME_HEADER_BYTES = 5U;

// A length above this is taken as garbage.
constexpr uint32_t MAX_FRAME_BYTES = 256U * 1024U * 1024U;

}  // namespace iv::host
