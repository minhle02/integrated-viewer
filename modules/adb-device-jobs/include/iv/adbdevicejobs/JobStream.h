#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace iv::adbdevicejobs {

// What a stream connects to.
enum StreamKind : uint8_t {
  STREAM_KIND_PROCESS = 0,     // a shell command
  STREAM_KIND_TCP,             // a TCP port of the device
  STREAM_KIND_LOCAL_ABSTRACT,  // a Unix socket of the device
  STREAM_KIND_MAX,
};

struct StreamTarget {
  StreamKind kind = STREAM_KIND_PROCESS;
  std::string text;    // the command, or the socket's name
  uint16_t port = 0U;  // of TCP

  bool operator==(const StreamTarget&) const = default;
};

enum StreamState : uint8_t {
  STREAM_STATE_OPENING = 0,
  STREAM_STATE_OPEN,
  STREAM_STATE_ENDED,
  STREAM_STATE_MAX,
};

// Why a stream ended, when not as it should.
enum StreamFault : uint8_t {
  STREAM_FAULT_NONE = 0,  // the other side closed it, or the app did
  STREAM_FAULT_NO_DEVICE,
  STREAM_FAULT_FAILED,  // it did not open, or the connection broke
  STREAM_FAULT_MAX,
};

enum StreamOutput : uint8_t {
  STREAM_OUTPUT_STDOUT = 0,  // also all of a socket
  STREAM_OUTPUT_STDERR,
  STREAM_OUTPUT_MAX,
};

// How many bytes a stream keeps. The defaults suit a stream of the device.
struct JobStreamLimits {
  // The most bytes of output that wait, of both outputs together. Past it,
  // the stream is full, and the loop stops reading it.
  size_t waiting = size_t{1} << 20U;
  // The most bytes to send that wait. The app waits past it.
  size_t toSend = size_t{1} << 20U;
};

// A connection of the app to a device that stays open: the bytes that came,
// and those to send. The device loop fills it, and the app reads it on the UI
// thread. No call waits. Each call is safe on any thread.
class JobStream {
 public:
  // The limits of a stream that is made with none.
  static constexpr size_t MOST_WAITING = JobStreamLimits{}.waiting;
  static constexpr size_t MOST_TO_SEND = JobStreamLimits{}.toSend;
  // A line longer than this comes in pieces of this size.
  static constexpr size_t LONGEST_LINE = size_t{64} << 10U;

  // What the hub gives, to hear of the stream. They may be called after the
  // stream's connection has ended: they must then do nothing.
  struct Hooks {
    // The app should look at the stream. Without the lock.
    std::function<void()> wake;
    // End the connection now. Without the lock.
    std::function<void()> cancel;
    // Bytes to send, or the end of the input, wait: call takeToSend. Without
    // the lock. It is not called again until takeToSend finds nothing.
    std::function<void()> toSend;
    // The stream is full (true), or has room again (false). Called under the
    // lock, so that the two come in order: it must not call the stream.
    std::function<void(bool)> fill;
  };

  JobStream() = default;
  explicit JobStream(const JobStreamLimits& i_limits);
  JobStream(const JobStream&) = delete;
  JobStream& operator=(const JobStream&) = delete;

  // The hub's side.

  void setHooks(Hooks i_hooks);
  // i_separate: the errors come apart from the output, with an exit code.
  void opened(bool i_separate);
  // Takes the bytes, past the limit too. False: the stream ended; drop
  // them.
  bool append(StreamOutput i_output, std::span<const std::byte> i_bytes);
  void exited(int32_t i_code);
  // The stream has ended. Bytes that came stay to be read. A later end, and
  // one after close, does not change the fault.
  void end(StreamFault i_fault, std::string i_message = {});
  // The bytes to send, in o_bytes, which may be none. True: the input has
  // ended after them. None: the stream has ended. When there is nothing, the
  // next send or closeInput calls toSend again.
  std::optional<bool> takeToSend(std::string& o_bytes);

  // The app's side.

  StreamState state() const;
  StreamFault fault() const;
  std::string message() const;
  bool separate() const;
  std::optional<int32_t> exitCode() const;
  // The bytes of the output that wait.
  size_t waiting(StreamOutput i_output) const;
  // True when no more bytes come to the output: it ended, and none wait.
  bool drained(StreamOutput i_output) const;
  // At most i_most bytes that wait. Empty: none now.
  std::string take(StreamOutput i_output, size_t i_most);
  // A whole line, with no "\n" and no "\r" before it; a piece of LONGEST_LINE;
  // or the last bytes, at the end. None: not yet.
  std::optional<std::string> takeLine(StreamOutput i_output);
  bool hasLine(StreamOutput i_output) const;
  // False: the limit of bytes to send waits already, or the input has ended.
  bool canSend() const;
  // Adds the bytes to send, past the limit too.
  void send(std::string_view i_bytes);
  void closeInput();
  // Ends the stream at once, and the connection. What waits is dropped.
  void close();

 private:
  struct Output {
    std::string bytes;
    size_t taken = 0U;  // of bytes, already read
  };

  size_t waitingLocked(StreamOutput i_output) const;
  std::optional<size_t> lineEnd(const Output& i_output) const;
  void compact(Output& o_output);
  // Tells the hub that the stream has room again, if it was full.
  void tellRoomLocked();
  // Marks that the hub takes the bytes now. Gives the hook to call, if it
  // was not taking them yet.
  std::function<void()> toSendLocked();
  void wake();

  JobStreamLimits m_limits;
  mutable std::mutex m_mutex;
  Hooks m_hooks;
  StreamState m_state = STREAM_STATE_OPENING;
  StreamFault m_fault = STREAM_FAULT_NONE;
  std::string m_message;
  bool m_separate = false;
  std::optional<int32_t> m_exitCode;
  std::array<Output, STREAM_OUTPUT_MAX> m_outputs;
  std::string m_toSend;
  bool m_inputClosed = false;
  bool m_inputEndTaken = false;  // the hub has the end of the input
  bool m_sending = false;        // the hub takes the bytes: toSend was called
  bool m_full = false;           // fill(true) was told, and not fill(false) yet
};

}  // namespace iv::adbdevicejobs
