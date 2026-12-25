#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <format>
#include <string>
#include <system_error>
#include <vector>

#include "PollSockets.h"
#include "iv/base/Log.h"

namespace iv::platform {
namespace {

#ifdef MSG_NOSIGNAL
constexpr int32_t SEND_FLAGS = MSG_NOSIGNAL;
#else
constexpr int32_t SEND_FLAGS = 0;  // SO_NOSIGPIPE is set instead
#endif

base::Error systemError(const char* const i_what, const int32_t i_code) {
  return {
      base::ERROR_CODE_IO,
      std::format("{}: {}", i_what, std::generic_category().message(i_code))};
}

// Flags of the system are signed ints: they are joined as unsigned.
int32_t joined(const int32_t i_flags, const int32_t i_more) {
  return static_cast<int32_t>(static_cast<uint32_t>(i_flags) |
                              static_cast<uint32_t>(i_more));
}

bool has(const int16_t i_flags, const int32_t i_flag) {
  return (static_cast<uint32_t>(static_cast<uint16_t>(i_flags)) &
          static_cast<uint32_t>(i_flag)) != 0U;
}

int32_t fdOf(const SocketHandle i_socket) {
  return static_cast<int32_t>(i_socket);
}

// Does not wait, and is not kept by a program this one starts.
void prepare(const int32_t i_fd) {
  ::fcntl(i_fd, F_SETFD, FD_CLOEXEC);
  ::fcntl(i_fd, F_SETFL, joined(::fcntl(i_fd, F_GETFL, 0), O_NONBLOCK));
}

}  // namespace

std::expected<SocketHandle, base::Error> PollSockets::connectLoopback(
    const uint16_t i_port, bool& o_connected) {
  const int32_t fd = ::socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) {
    return std::unexpected(systemError("cannot make a socket", errno));
  }
  prepare(fd);
#ifdef SO_NOSIGPIPE
  // A write to a closed connection gives an error instead of ending the app.
  const int32_t on = 1;
  ::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#endif
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(i_port);
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  // connect takes every kind of address through this one type.
  if (::connect(fd, reinterpret_cast<const sockaddr*>(&address),
                sizeof(address)) == 0) {
    o_connected = true;
    return fd;
  }
  if (errno == EINPROGRESS || errno == EINTR) {
    o_connected = false;
    return fd;
  }
  const int32_t code = errno;
  ::close(fd);
  return std::unexpected(systemError("cannot connect to the adb server", code));
}

std::optional<base::Error> PollSockets::connectError(
    const SocketHandle i_socket) {
  int32_t code = 0;
  socklen_t size = sizeof(code);
  if (::getsockopt(fdOf(i_socket), SOL_SOCKET, SO_ERROR, &code, &size) != 0) {
    code = errno;
  }
  if (code == 0) {
    return std::nullopt;
  }
  return systemError("cannot connect to the adb server", code);
}

IoResult PollSockets::receive(const SocketHandle i_socket,
                              const std::span<std::byte> o_bytes) {
  const ssize_t count =
      ::recv(fdOf(i_socket), o_bytes.data(), o_bytes.size(), 0);
  if (count > 0) {
    return {IO_STATUS_DONE, static_cast<size_t>(count), std::nullopt};
  }
  if (count == 0 || errno == ECONNRESET) {
    return {IO_STATUS_ENDED, 0U, std::nullopt};
  }
  if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
    return {IO_STATUS_WOULD_BLOCK, 0U, std::nullopt};
  }
  return {IO_STATUS_FAILED, 0U,
          systemError("cannot read from the adb server", errno)};
}

IoResult PollSockets::transmit(const SocketHandle i_socket,
                               const std::span<const std::byte> i_bytes) {
  const ssize_t count =
      ::send(fdOf(i_socket), i_bytes.data(), i_bytes.size(), SEND_FLAGS);
  if (count >= 0) {
    return {IO_STATUS_DONE, static_cast<size_t>(count), std::nullopt};
  }
  if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
    return {IO_STATUS_WOULD_BLOCK, 0U, std::nullopt};
  }
  return {IO_STATUS_FAILED, 0U,
          systemError("cannot write to the adb server", errno)};
}

void PollSockets::close(const SocketHandle i_socket) {
  ::close(fdOf(i_socket));
}

std::expected<void, base::Error> PollSockets::poll(
    const std::span<PollEntry> o_entries, const int32_t i_timeoutMs) {
  std::vector<pollfd> watched;
  watched.reserve(o_entries.size());
  for (const PollEntry& entry : o_entries) {
    const int32_t events =
        joined(entry.wantRead ? POLLIN : 0, entry.wantWrite ? POLLOUT : 0);
    watched.push_back(
        pollfd{fdOf(entry.handle), static_cast<int16_t>(events), 0});
  }
  const int32_t count =
      ::poll(watched.data(), static_cast<nfds_t>(watched.size()), i_timeoutMs);
  if (count < 0) {
    if (errno == EINTR) {
      return {};
    }
    return std::unexpected(
        systemError("cannot wait for the adb server", errno));
  }
  for (size_t index = 0U; index < o_entries.size(); ++index) {
    const int16_t happened = watched[index].revents;
    const bool failed = has(happened, POLLERR) || has(happened, POLLHUP) ||
                        has(happened, POLLNVAL);
    o_entries[index].readable = has(happened, POLLIN) || failed;
    o_entries[index].writable = has(happened, POLLOUT) || failed;
  }
  return {};
}

std::expected<std::pair<SocketHandle, SocketHandle>, base::Error>
PollSockets::wakePair() {
  std::array<int32_t, 2U> ends{-1, -1};
  if (::pipe(ends.data()) != 0) {
    return std::unexpected(systemError("cannot make a pipe", errno));
  }
  prepare(ends[0]);
  prepare(ends[1]);
  return std::pair<SocketHandle, SocketHandle>(ends[0], ends[1]);
}

void PollSockets::poke(const SocketHandle i_writer) {
  const std::byte byte{};
  // A full pipe wakes the poll already.
  [[maybe_unused]] const ssize_t written = ::write(fdOf(i_writer), &byte, 1U);
}

void PollSockets::drain(const SocketHandle i_reader) {
  std::array<std::byte, 64U> bytes{};
  while (::read(fdOf(i_reader), bytes.data(), bytes.size()) > 0) {
  }
}

}  // namespace iv::platform
