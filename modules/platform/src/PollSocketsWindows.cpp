#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>

#include <array>
#include <format>
#include <string>
#include <system_error>
#include <vector>

#include "PollSockets.h"
#include "iv/base/Log.h"

#pragma comment(lib, "Ws2_32.lib")

namespace iv::platform {
namespace {

// Winsock must be started before any socket call, and only once.
class WinsockInit {
 public:
  WinsockInit() {
    WSADATA data{};
    ::WSAStartup(MAKEWORD(2, 2), &data);
  }
  WinsockInit(const WinsockInit&) = delete;
  WinsockInit& operator=(const WinsockInit&) = delete;
  ~WinsockInit() { ::WSACleanup(); }
};

void ensureStarted() { static const WinsockInit init; }

base::Error systemError(const char* const i_what, const int32_t i_code) {
  return {
      base::ERROR_CODE_IO,
      std::format("{}: {}", i_what, std::system_category().message(i_code))};
}

SOCKET socketOf(const SocketHandle i_socket) {
  return static_cast<SOCKET>(i_socket);
}

SocketHandle handleOf(const SOCKET i_socket) {
  return static_cast<SocketHandle>(i_socket);
}

void makeNonBlocking(const SOCKET i_socket) {
  u_long on = 1;
  ::ioctlsocket(i_socket, FIONBIO, &on);
}

bool wouldBlock(const int32_t i_code) {
  return i_code == WSAEWOULDBLOCK || i_code == WSAEINPROGRESS ||
         i_code == WSAEINTR;
}

}  // namespace

std::expected<SocketHandle, base::Error> PollSockets::connectLoopback(
    const uint16_t i_port, bool& o_connected) {
  ensureStarted();
  const SOCKET socket = ::socket(AF_INET, SOCK_STREAM, 0);
  if (socket == INVALID_SOCKET) {
    return std::unexpected(
        systemError("cannot make a socket", ::WSAGetLastError()));
  }
  makeNonBlocking(socket);
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(i_port);
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (::connect(socket, reinterpret_cast<const sockaddr*>(&address),
                sizeof(address)) == 0) {
    o_connected = true;
    return handleOf(socket);
  }
  const int32_t code = ::WSAGetLastError();
  if (wouldBlock(code)) {
    o_connected = false;
    return handleOf(socket);
  }
  ::closesocket(socket);
  return std::unexpected(systemError("cannot connect to the adb server", code));
}

std::optional<base::Error> PollSockets::connectError(
    const SocketHandle i_socket) {
  int32_t code = 0;
  int32_t size = sizeof(code);
  if (::getsockopt(socketOf(i_socket), SOL_SOCKET, SO_ERROR,
                   reinterpret_cast<char*>(&code), &size) != 0) {
    code = ::WSAGetLastError();
  }
  if (code == 0) {
    return std::nullopt;
  }
  return systemError("cannot connect to the adb server", code);
}

IoResult PollSockets::receive(const SocketHandle i_socket,
                              const std::span<std::byte> o_bytes) {
  const int32_t count =
      ::recv(socketOf(i_socket), reinterpret_cast<char*>(o_bytes.data()),
             static_cast<int32_t>(o_bytes.size()), 0);
  if (count > 0) {
    return {IO_STATUS_DONE, static_cast<size_t>(count), std::nullopt};
  }
  if (count == 0) {
    return {IO_STATUS_ENDED, 0U, std::nullopt};
  }
  const int32_t code = ::WSAGetLastError();
  if (code == WSAECONNRESET) {
    return {IO_STATUS_ENDED, 0U, std::nullopt};
  }
  if (wouldBlock(code)) {
    return {IO_STATUS_WOULD_BLOCK, 0U, std::nullopt};
  }
  return {IO_STATUS_FAILED, 0U,
          systemError("cannot read from the adb server", code)};
}

IoResult PollSockets::transmit(const SocketHandle i_socket,
                               const std::span<const std::byte> i_bytes) {
  const int32_t count =
      ::send(socketOf(i_socket), reinterpret_cast<const char*>(i_bytes.data()),
             static_cast<int32_t>(i_bytes.size()), 0);
  if (count >= 0) {
    return {IO_STATUS_DONE, static_cast<size_t>(count), std::nullopt};
  }
  const int32_t code = ::WSAGetLastError();
  if (wouldBlock(code)) {
    return {IO_STATUS_WOULD_BLOCK, 0U, std::nullopt};
  }
  return {IO_STATUS_FAILED, 0U,
          systemError("cannot write to the adb server", code)};
}

void PollSockets::close(const SocketHandle i_socket) {
  ::closesocket(socketOf(i_socket));
}

// Before Windows 10 version 2004, WSAPoll did not report a connection that
// failed. The adb server is on this machine, so a refusal comes at once and
// connect itself reports it there.
std::expected<void, base::Error> PollSockets::poll(
    const std::span<PollEntry> o_entries, const int32_t i_timeoutMs) {
  std::vector<WSAPOLLFD> watched;
  watched.reserve(o_entries.size());
  for (const PollEntry& entry : o_entries) {
    const auto events = static_cast<SHORT>((entry.wantRead ? POLLRDNORM : 0) |
                                           (entry.wantWrite ? POLLWRNORM : 0));
    watched.push_back(WSAPOLLFD{socketOf(entry.handle), events, 0});
  }
  const int32_t count = ::WSAPoll(
      watched.data(), static_cast<ULONG>(watched.size()), i_timeoutMs);
  if (count == SOCKET_ERROR) {
    const int32_t code = ::WSAGetLastError();
    if (code == WSAEINTR) {
      return {};
    }
    return std::unexpected(systemError("cannot wait for the adb server", code));
  }
  for (size_t index = 0U; index < o_entries.size(); ++index) {
    const SHORT happened = watched[index].revents;
    const bool failed = (happened & (POLLERR | POLLHUP | POLLNVAL)) != 0;
    o_entries[index].readable = (happened & POLLRDNORM) != 0 || failed;
    o_entries[index].writable = (happened & POLLWRNORM) != 0 || failed;
  }
  return {};
}

// Windows has no socketpair() and cannot poll a pipe, so the pair is two
// loopback sockets, made through a throwaway listener.
std::expected<std::pair<SocketHandle, SocketHandle>, base::Error>
PollSockets::wakePair() {
  ensureStarted();
  const SOCKET listener = ::socket(AF_INET, SOCK_STREAM, 0);
  if (listener == INVALID_SOCKET) {
    return std::unexpected(
        systemError("cannot make a socket", ::WSAGetLastError()));
  }
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  int32_t length = sizeof(address);
  if (::bind(listener, reinterpret_cast<sockaddr*>(&address),
             sizeof(address)) != 0 ||
      ::listen(listener, 1) != 0 ||
      ::getsockname(listener, reinterpret_cast<sockaddr*>(&address), &length) !=
          0) {
    const int32_t code = ::WSAGetLastError();
    ::closesocket(listener);
    return std::unexpected(systemError("cannot make a socket", code));
  }
  const SOCKET writer = ::socket(AF_INET, SOCK_STREAM, 0);
  if (writer == INVALID_SOCKET ||
      ::connect(writer, reinterpret_cast<sockaddr*>(&address),
                sizeof(address)) != 0) {
    const int32_t code = ::WSAGetLastError();
    if (writer != INVALID_SOCKET) {
      ::closesocket(writer);
    }
    ::closesocket(listener);
    return std::unexpected(systemError("cannot make a socket", code));
  }
  const SOCKET reader = ::accept(listener, nullptr, nullptr);
  ::closesocket(listener);
  if (reader == INVALID_SOCKET) {
    const int32_t code = ::WSAGetLastError();
    ::closesocket(writer);
    return std::unexpected(systemError("cannot make a socket", code));
  }
  makeNonBlocking(reader);
  makeNonBlocking(writer);
  return std::pair<SocketHandle, SocketHandle>(handleOf(reader),
                                               handleOf(writer));
}

void PollSockets::poke(const SocketHandle i_writer) {
  const char byte = 0;
  // A full buffer wakes the poll already.
  ::send(socketOf(i_writer), &byte, 1, 0);
}

void PollSockets::drain(const SocketHandle i_reader) {
  std::array<char, 64U> bytes{};
  while (::recv(socketOf(i_reader), bytes.data(),
                static_cast<int32_t>(bytes.size()), 0) > 0) {
  }
}

}  // namespace iv::platform
