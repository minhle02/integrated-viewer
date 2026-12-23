#pragma once

#include <array>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace iv::scrcpy {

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

// A connection of the app to a device that stays open: the bytes that came,
// and those to send. The mirror's threads fill it, and the app reads it on the
// UI thread, so no call of the app's side waits. Each call is safe on any
// thread.
class MirrorStream {
 public:
  // The most bytes of output that wait, of both outputs together. The thread
  // that reads the device waits for room past it.
  static constexpr size_t MOST_WAITING = size_t{1} << 20U;
  // The most bytes to send that wait. The app waits past it.
  static constexpr size_t MOST_TO_SEND = size_t{1} << 20U;
  // A line longer than this comes in pieces of this size.
  static constexpr size_t LONGEST_LINE = size_t{64} << 10U;

  // What the run of the stream gives, once it opened. Each is called without
  // the lock, and may be called after the run has ended: it must then do
  // nothing.
  struct Hooks {
    std::function<void()> wake;          // the app should look at the stream
    std::function<void()> cancel;        // end the connection now
    std::function<void()> startSending;  // bytes, or the end of input, wait
  };

  MirrorStream() = default;
  MirrorStream(const MirrorStream&) = delete;
  MirrorStream& operator=(const MirrorStream&) = delete;

  // The mirror's side.

  void setHooks(Hooks i_hooks);
  // i_separate: the errors come apart from the output, with an exit code.
  void opened(bool i_separate);
  // Waits while MOST_WAITING bytes wait. False: the stream ended; drop it all.
  bool append(StreamOutput i_output, std::span<const std::byte> i_bytes);
  void exited(int32_t i_code);
  // The stream has ended. Bytes that came stay to be read. A later end, and
  // one after close, does not change the fault.
  void end(StreamFault i_fault, std::string i_message = {});
  // Waits for bytes to send, the end of the input, or the end of the stream.
  // i_bytes gets the bytes. True: the input has ended after them. None: the
  // stream has ended.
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
  // False: MOST_TO_SEND bytes wait already, or the input has ended.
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
  void wake();

  mutable std::mutex m_mutex;
  std::condition_variable m_changed;
  Hooks m_hooks;
  StreamState m_state = STREAM_STATE_OPENING;
  StreamFault m_fault = STREAM_FAULT_NONE;
  std::string m_message;
  bool m_separate = false;
  std::optional<int32_t> m_exitCode;
  std::array<Output, STREAM_OUTPUT_MAX> m_outputs;
  std::string m_toSend;
  bool m_inputClosed = false;
  bool m_inputEndTaken = false;  // the sender has the end of the input
  bool m_sendStarted = false;    // startSending was called, or is due
};

}  // namespace iv::scrcpy
