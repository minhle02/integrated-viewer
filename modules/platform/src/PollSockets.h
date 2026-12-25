#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <utility>

#include "iv/base/Error.h"

namespace iv::platform {

// A socket of the system as a number: a file descriptor on POSIX, a SOCKET on
// Windows. -1 is none.
using SocketHandle = int64_t;

constexpr SocketHandle NO_SOCKET = -1;

// One socket to poll: what to wait for, and what came.
struct PollEntry {
  SocketHandle handle = NO_SOCKET;
  bool wantRead = false;
  bool wantWrite = false;
  bool readable = false;  // or ended, or failed: a read tells which
  bool writable = false;  // or failed: a write tells which
};

// How a read or a write that does not wait came out.
enum IoStatus : uint8_t {
  IO_STATUS_DONE = 0,     // size bytes moved
  IO_STATUS_WOULD_BLOCK,  // nothing to move now
  IO_STATUS_ENDED,        // the other end closed
  IO_STATUS_FAILED,       // see error
  IO_STATUS_MAX,
};

struct IoResult {
  IoStatus status = IO_STATUS_DONE;
  size_t size = 0U;
  std::optional<base::Error> error;
};

// The calls of the system that PollReactor needs, one file for each system.
// None of them waits, except poll.
class PollSockets {
 public:
  // Starts a connection to a port of this machine. o_connected says whether
  // it is open already; if not, the socket becomes writable when the
  // connection is done, and connectError tells how it went.
  static std::expected<SocketHandle, base::Error> connectLoopback(
      uint16_t i_port, bool& o_connected);

  // The error of a connection that was started, if it failed.
  static std::optional<base::Error> connectError(SocketHandle i_socket);

  static IoResult receive(SocketHandle i_socket, std::span<std::byte> o_bytes);
  static IoResult transmit(SocketHandle i_socket,
                           std::span<const std::byte> i_bytes);
  static void close(SocketHandle i_socket);

  // Waits until an entry is ready, or the time is over. -1 waits forever. A
  // wait cut short by a signal is not an error.
  static std::expected<void, base::Error> poll(std::span<PollEntry> o_entries,
                                               int32_t i_timeoutMs);

  // Two connected ends that do not wait: a byte written to the second makes
  // the first readable. It wakes a poll from another thread.
  static std::expected<std::pair<SocketHandle, SocketHandle>, base::Error>
  wakePair();

  // Writes one byte to the writing end of a wake pair.
  static void poke(SocketHandle i_writer);

  // Reads all that waits on the reading end of a wake pair.
  static void drain(SocketHandle i_reader);
};

}  // namespace iv::platform
