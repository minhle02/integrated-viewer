#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/FileRef.h"

// The app's way to the devices of where it runs: it streams their logs into
// files, which the engine reads like any other.

namespace iv::logcat {

// The devices there are now. It is sent when that changes.
struct DeviceList {
  std::vector<ports::Device> devices;
  std::optional<base::Error> error;  // why they cannot be known
};

enum StreamStatus : uint8_t {
  STREAM_STATUS_STARTING = 0,  // its file is made
  STREAM_STATUS_RUNNING,
  STREAM_STATUS_STOPPED,
  STREAM_STATUS_MAX,
};

// How a stream is doing.
struct StreamChanged {
  uint64_t ticket = 0U;  // that of the start it began with
  StreamStatus status = STREAM_STATUS_STARTING;
  std::optional<base::Error> error;  // why it stopped, if not asked to
  // The file the stream is written to, of the CAPTURES volume. Its path is
  // empty if none could be made.
  ports::FileRef file = {};
};

using StreamEvent = std::variant<DeviceList, StreamChanged>;

// What the app asks of a Streamer, as data: for a Streamer at the other end of
// a connection, and for the app's commands.

// Stream the log of this device.
struct StartStream {
  std::string serial;
  uint64_t ticket = 0U;  // what the stream's news is told with
};
// End the stream. What it brought stays.
struct StopStream {};
// Try to reach the devices again.
struct RetryDevices {};

using StreamRequest = std::variant<StartStream, StopStream, RetryDevices>;

// No call waits for a device or a file. Any thread may call it.
class Streamer {
 public:
  Streamer() = default;
  Streamer(const Streamer&) = delete;
  Streamer& operator=(const Streamer&) = delete;
  virtual ~Streamer() = default;

  // Ends the stream there is, and writes the log of the device into a new file.
  // What becomes of it is told with i_ticket, the asker's own number.
  virtual void start(const std::string& i_serial, const uint64_t i_ticket) = 0;

  // Ends the stream. What it brought stays in its file.
  virtual void stop() = 0;

  // Tries to reach the devices again, starting their server if need be.
  virtual void retry() = 0;

  // Takes the waiting events, oldest first. Of DeviceList only the newest is
  // kept.
  virtual std::vector<StreamEvent> drain() = 0;
};

}  // namespace iv::logcat
