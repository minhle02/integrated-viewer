#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>

#include "PollSockets.h"
#include "iv/base/Error.h"
#include "iv/ports/Reactor.h"

namespace iv::platform {

// A process that PollReactor started, and the ends of its input and output.
// The numbers are the system's: on POSIX, a pid and the parent's end of a
// socket pair; on Windows, a process HANDLE and two pipe HANDLEs.
struct ChildProcess {
  int64_t process = -1;
  // The end to poll, where the system can poll it (POSIX). NO_SOCKET where it
  // cannot (Windows): the reactor then tries the pipes on each pass.
  SocketHandle socket = NO_SOCKET;
  int64_t input = -1;   // Windows: the pipe to the child's input
  int64_t output = -1;  // Windows: the pipe from the child's output
  // The error output, when it comes apart: the end to poll (POSIX), or the
  // pipe (Windows).
  SocketHandle errors = NO_SOCKET;
  int64_t errorOutput = -1;
  // The end ends the programs that it started too: its process group (POSIX),
  // or its job (Windows).
  bool group = false;
  int64_t job = -1;  // Windows
};

// How a process ended.
struct ChildExit {
  std::optional<int32_t> code;       // it ended by itself
  std::optional<base::Error> error;  // a signal ended it, or it cannot be read
};

// The calls of the system that PollReactor needs for processes, one file for
// each system. None of them waits, apart from reap.
class PollProcesses {
 public:
  // Starts the program. Its input, output and errors go to one end that does
  // not wait; with separateErrors, its errors go to a second end. No other
  // file of this program stays open in the child.
  static std::expected<ChildProcess, base::Error> spawn(
      const ports::Process& i_process);

  static IoResult read(const ChildProcess& i_child,
                       std::span<std::byte> o_bytes);
  static IoResult write(const ChildProcess& i_child,
                        std::span<const std::byte> i_bytes);
  // Reads the error output of a child whose errors come apart.
  static IoResult readErrors(const ChildProcess& i_child,
                             std::span<std::byte> o_bytes);

  // How the process ended, if it did. On POSIX this reaps it, so ask again
  // only until it gives a value.
  static std::optional<ChildExit> exited(const ChildProcess& i_child);

  // Asks the process to end (SIGTERM). On Windows there is no such request:
  // this kills it.
  static void stop(const ChildProcess& i_child);
  // Kills the process (SIGKILL), and waits until the system has ended it.
  static void reap(const ChildProcess& i_child);

  // The child sees the end of its input. Its output stays.
  static void closeInput(ChildProcess& o_child);
  // Closes the ends of the input, the output and the errors.
  static void closeIo(ChildProcess& o_child);
  // Lets the process go, once it has ended (Windows: its HANDLE).
  static void release(ChildProcess& o_child);
};

}  // namespace iv::platform
