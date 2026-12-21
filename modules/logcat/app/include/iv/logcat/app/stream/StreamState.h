#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/api/Streamer.h"
#include "iv/ports/FileRef.h"

namespace iv::logcat {

// No stream is shown: files are open, or nothing is.
struct StreamNone {};
// The device's log is being opened.
struct StreamStarting {};
struct StreamRunning {};
// The stream is over. What it brought stays shown.
struct StreamStopped {
  std::optional<base::Error> error;  // why, if the user did not ask for it
};
using StreamPhase =
    std::variant<StreamNone, StreamStarting, StreamRunning, StreamStopped>;

// The devices, and the stream shown if there is one. Whether the view is paused
// is not here: it is whether the log is being followed.
struct StreamState {
  std::vector<ports::Device> devices;
  std::optional<base::Error> devicesError;  // why they cannot be known
  std::optional<std::string> chosen;        // the serial of the device picked
  // A capture of another window that the next stream joins, as soon as the
  // device picked is ready (see StartStream).
  std::optional<ports::FileRef> join;
  StreamPhase phase;
  // Of the stream shown.
  std::string serial;
  ports::FileRef file;      // what it is written to, once told
  uint64_t ticket = 0U;     // of the stream asked for last
  uint64_t lineCount = 0U;  // lines of it read so far
  JoinState joinState = JOIN_STATE_NONE;
  std::optional<base::Error> readError;
};

}  // namespace iv::logcat
