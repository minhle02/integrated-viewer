#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <string>
#include <system_error>
#include <utility>

#include "iv/base/Log.h"
#include "iv/platform/SocketTransport.h"

#pragma comment(lib, "Ws2_32.lib")

namespace iv::platform {
namespace {

// A write that finds no room waits this long at a time.
constexpr std::chrono::milliseconds WRITE_WAIT{1000};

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

base::Error systemError(const char* const i_what) {
  const std::string message =
      std::format("{}: {}", i_what,
                  std::system_category().message(::WSAGetLastError()));
  IV_LOG_WARNING("{}", message);
  return {base::ERROR_CODE_IO, message};
}

// A socket that closes with its owner.
class Socket {
 public:
  explicit Socket(const SOCKET i_value) : m_value(i_value) {}
  Socket(Socket&& i_other) noexcept
      : m_value(std::exchange(i_other.m_value, INVALID_SOCKET)) {}
  Socket(const Socket&) = delete;
  Socket& operator=(const Socket&) = delete;
  Socket& operator=(Socket&&) = delete;
  ~Socket() {
    if (m_value != INVALID_SOCKET) {
      ::closesocket(m_value);
    }
  }

  SOCKET value() const { return m_value; }

 private:
  SOCKET m_value;
};

// A connected pair of loopback sockets, standing in for POSIX's pipe: one is
// written to from cancel(), the other watched by every wait. Windows has no
// socketpair(), so the pair is made through a throwaway listener.
std::expected<std::pair<Socket, Socket>, base::Error> wakePair() {
  const Socket listener(::socket(AF_INET, SOCK_STREAM, 0));
  if (listener.value() == INVALID_SOCKET) {
    return std::unexpected(systemError("cannot make a socket"));
  }
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (::bind(listener.value(), reinterpret_cast<sockaddr*>(&address),
             sizeof(address)) != 0 ||
      ::listen(listener.value(), 1) != 0) {
    return std::unexpected(systemError("cannot make a socket"));
  }
  int32_t length = sizeof(address);
  if (::getsockname(listener.value(), reinterpret_cast<sockaddr*>(&address),
                    &length) != 0) {
    return std::unexpected(systemError("cannot make a socket"));
  }

  Socket writer(::socket(AF_INET, SOCK_STREAM, 0));
  if (writer.value() == INVALID_SOCKET) {
    return std::unexpected(systemError("cannot make a socket"));
  }
  if (::connect(writer.value(), reinterpret_cast<sockaddr*>(&address),
                sizeof(address)) != 0) {
    return std::unexpected(systemError("cannot make a socket"));
  }
  Socket reader(::accept(listener.value(), nullptr, nullptr));
  if (reader.value() == INVALID_SOCKET) {
    return std::unexpected(systemError("cannot make a socket"));
  }
  return std::pair<Socket, Socket>(std::move(reader), std::move(writer));
}

// A connected socket. Cancelling writes to the wake pair that every wait also
// watches, and the byte is never read, so that later waits wake too.
class SocketStream final : public adb::Stream {
 public:
  SocketStream(Socket i_socket, Socket i_wakeRead, Socket i_wakeWrite)
      : m_socket(std::move(i_socket)),
        m_wakeRead(std::move(i_wakeRead)),
        m_wakeWrite(std::move(i_wakeWrite)) {}

  std::expected<base::ReadResult, base::Error> read(
      const std::span<std::byte> o_buffer,
      const std::chrono::milliseconds i_timeout) override {
    const auto ready = wait(POLLRDNORM, i_timeout);
    if (!ready) {
      return std::unexpected(ready.error());
    }
    if (m_cancelled) {
      return base::ReadResult{base::READ_STATE_END, 0U};
    }
    if (!*ready) {
      return base::ReadResult{base::READ_STATE_TIMEOUT, 0U};
    }
    const int32_t count =
        ::recv(m_socket.value(), reinterpret_cast<char*>(o_buffer.data()),
               static_cast<int32_t>(o_buffer.size()), 0);
    if (count > 0) {
      return base::ReadResult{base::READ_STATE_DATA,
                              static_cast<size_t>(count)};
    }
    if (count == 0) {
      return base::ReadResult{base::READ_STATE_END, 0U};
    }
    const int32_t error = ::WSAGetLastError();
    if (error == WSAECONNRESET || error == WSAECONNABORTED) {
      return base::ReadResult{base::READ_STATE_END, 0U};
    }
    if (error == WSAEWOULDBLOCK || error == WSAEINTR) {
      return base::ReadResult{base::READ_STATE_TIMEOUT, 0U};
    }
    return std::unexpected(systemError("cannot read from the adb server"));
  }

  std::expected<void, base::Error> write(
      const std::span<const std::byte> i_bytes) override {
    std::span<const std::byte> rest = i_bytes;
    while (!rest.empty()) {
      const auto ready = wait(POLLWRNORM, WRITE_WAIT);
      if (!ready) {
        return std::unexpected(ready.error());
      }
      if (m_cancelled) {
        return std::unexpected(
            base::Error{base::ERROR_CODE_IO, "the connection was cancelled"});
      }
      if (!*ready) {
        continue;
      }
      const int32_t count =
          ::send(m_socket.value(), reinterpret_cast<const char*>(rest.data()),
                 static_cast<int32_t>(rest.size()), 0);
      if (count < 0) {
        const int32_t error = ::WSAGetLastError();
        if (error == WSAEWOULDBLOCK || error == WSAEINTR) {
          continue;
        }
        return std::unexpected(systemError("cannot write to the adb server"));
      }
      rest = rest.subspan(static_cast<size_t>(count));
    }
    return {};
  }

  void cancel() override {
    if (!m_cancelled.exchange(true)) {
      const char byte = 0;
      // It cannot fail in a way that anything could be done about.
      [[maybe_unused]] const int32_t written =
          ::send(m_wakeWrite.value(), &byte, 1, 0);
    }
  }

 private:
  // Whether the socket became ready for i_event in time. Also false when
  // cancelled.
  std::expected<bool, base::Error> wait(
      const int16_t i_event, const std::chrono::milliseconds i_timeout) {
    std::array<WSAPOLLFD, 2U> watched{
        WSAPOLLFD{m_socket.value(), i_event, 0},
        WSAPOLLFD{m_wakeRead.value(), POLLRDNORM, 0}};
    const auto timeout = static_cast<int32_t>(std::clamp<int64_t>(
        i_timeout.count(), 0, std::numeric_limits<int32_t>::max()));
    const int32_t count =
        ::WSAPoll(watched.data(), static_cast<ULONG>(watched.size()), timeout);
    if (count == SOCKET_ERROR) {
      if (::WSAGetLastError() == WSAEINTR) {
        return false;
      }
      return std::unexpected(systemError("cannot wait for the adb server"));
    }
    return count > 0 && watched[0].revents != 0;
  }

  Socket m_socket;
  Socket m_wakeRead;
  Socket m_wakeWrite;
  std::atomic<bool> m_cancelled{false};
};

}  // namespace

SocketTransport::SocketTransport(const uint16_t i_port) : m_port(i_port) {}

std::expected<std::unique_ptr<adb::Stream>, base::Error>
SocketTransport::open() {
  ensureStarted();
  Socket connection(::socket(AF_INET, SOCK_STREAM, 0));
  if (connection.value() == INVALID_SOCKET) {
    return std::unexpected(systemError("cannot make a socket"));
  }
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(m_port);
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (::connect(connection.value(), reinterpret_cast<sockaddr*>(&address),
                sizeof(address)) != 0) {
    return std::unexpected(systemError("cannot connect to the adb server"));
  }

  auto wake = wakePair();
  if (!wake) {
    return std::unexpected(wake.error());
  }
  IV_LOG_DEBUG("connected to the adb server on port {}", m_port);
  return std::make_unique<SocketStream>(
      std::move(connection), std::move(wake->first), std::move(wake->second));
}

}  // namespace iv::platform
