#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>

#include "iv/base/Error.h"
#include "iv/logcat/api/Streamer.h"
#include "iv/ports/GrowingFiles.h"

namespace iv::logcat {

// What the thread of a capture says of it, on that thread. `capture` is the
// capture's number.
class IngestListener {
 public:
  virtual ~IngestListener() = default;

  // Its file is made, and still empty.
  virtual void made(const uint64_t i_capture,
                    const std::filesystem::path& i_path) = 0;

  // The log of the device is being read.
  virtual void started(const uint64_t i_capture) = 0;

  // A stream that joins another capture has copied it: JOIN_STATE_JOINED, or
  // JOIN_STATE_GAP if the stream's first line was not found in it.
  virtual void joined(const uint64_t i_capture, const JoinState i_state) = 0;

  // More has been written. i_extent is how far the file goes now.
  virtual void grew(const uint64_t i_capture,
                    const ports::FileExtent& i_extent) = 0;

  // Nothing more will be written, and nothing else is said. i_extent is that of
  // the file in the end, which has ended, and i_error says why, if it was not
  // asked to stop.
  virtual void ended(const uint64_t i_capture,
                     const ports::FileExtent& i_extent,
                     std::optional<base::Error> i_error) = 0;
};

}  // namespace iv::logcat
