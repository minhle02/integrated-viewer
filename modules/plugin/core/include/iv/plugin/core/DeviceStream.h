#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace iv::plugin {

enum StreamPhase : uint8_t {
  STREAM_PHASE_OPENING = 0,
  STREAM_PHASE_OPEN,
  STREAM_PHASE_ENDED,
  STREAM_PHASE_MAX,
};

// Why a stream ended, when not as it should.
enum StreamError : uint8_t {
  STREAM_ERROR_NONE = 0,  // the other side closed it, or the plugin did
  STREAM_ERROR_NO_DEVICE,
  STREAM_ERROR_FAILED,
  STREAM_ERROR_MAX,
};

enum StreamChannel : uint8_t {
  STREAM_CHANNEL_STDOUT = 0,  // also all of a socket
  STREAM_CHANNEL_STDERR,
  STREAM_CHANNEL_MAX,
};

// A connection to the device that stays open: a process, or a socket. The
// device fills it on threads of its own. All calls are on the UI thread, and
// none waits: a task waits for what it needs in later frames.
class DeviceStream {
 public:
  // The most bytes of a read, and of a line: a longer line comes in pieces.
  static constexpr size_t MOST_READ = size_t{64} << 10U;

  DeviceStream() = default;
  DeviceStream(const DeviceStream&) = delete;
  DeviceStream& operator=(const DeviceStream&) = delete;
  virtual ~DeviceStream() = default;

  virtual StreamPhase phase() const = 0;
  virtual StreamError error() const = 0;
  // The device's reason for an error, such as "connection refused".
  virtual std::string message() const = 0;
  // The exit code of a process, once it came. None with no shell protocol 2.
  virtual std::optional<int32_t> exitCode() const = 0;

  // The bytes that wait to be read.
  virtual size_t waiting(StreamChannel i_channel) const = 0;
  // No more bytes come to the channel: it ended, and none wait.
  virtual bool drained(StreamChannel i_channel) const = 0;
  // At most i_most bytes that wait.
  virtual std::string take(StreamChannel i_channel, size_t i_most) = 0;
  // A line can be taken.
  virtual bool hasLine(StreamChannel i_channel) const = 0;
  // A whole line, with no "\n" and no "\r" before it; a piece of MOST_READ;
  // or the last bytes, at the end.
  virtual std::optional<std::string> takeLine(StreamChannel i_channel) = 0;

  // False: 1 MB waits to be sent already, or the stream is not open.
  virtual bool canWrite() const = 0;
  virtual void write(std::string_view i_bytes) = 0;
  virtual void closeInput() = 0;
  // Ends the stream at once. Later reads give nothing.
  virtual void close() = 0;
};

}  // namespace iv::plugin
