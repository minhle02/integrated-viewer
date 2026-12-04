#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <string>
#include <system_error>
#include <utility>

#include "iv/base/Log.h"
#include "iv/platform/SocketTransport.h"

namespace iv::platform {
namespace {

// A write that finds no room waits this long at a time.
constexpr std::chrono::milliseconds WRITE_WAIT{1000};

#ifdef MSG_NOSIGNAL
constexpr int32_t SEND_FLAGS = MSG_NOSIGNAL;
#else
constexpr int32_t SEND_FLAGS = 0;  // SO_NOSIGPIPE is set instead
#endif

base::Error systemError(const char* const i_what) {
  const std::string message =
      std::format("{}: {}", i_what, std::generic_category().message(errno));
  IV_LOG_WARNING("{}", message);
  return {base::ERROR_CODE_IO, message};
}

// A file descriptor that is closed with its owner.
class Descriptor {
 public:
  explicit Descriptor(const int32_t i_value) : m_value(i_value) {
    // So that a program this one starts does not keep it open.
    if (m_value >= 0) {
      ::fcntl(m_value, F_SETFD, FD_CLOEXEC);
    }
  }
  Descriptor(Descriptor&& i_other) noexcept
      : m_value(std::exchange(i_other.m_value, -1)) {}
  Descriptor(const Descriptor&) = delete;
  Descriptor& operator=(const Descriptor&) = delete;
  Descriptor& operator=(Descriptor&&) = delete;
  ~Descriptor() {
    if (m_value >= 0) {
      ::close(m_value);
    }
  }

  int32_t value() const { return m_value; }

 private:
  int32_t m_value;
};

// A connected socket. Cancelling writes to a pipe that every wait also watches,
// and the byte is never read, so that later waits wake too.
class SocketStream final : public adb::Stream {
 public:
  SocketStream(Descriptor i_socket, Descriptor i_wakeRead,
               Descriptor i_wakeWrite)
      : m_socket(std::move(i_socket)),
        m_wakeRead(std::move(i_wakeRead)),
        m_wakeWrite(std::move(i_wakeWrite)) {}

  std::expected<base::ReadResult, base::Error> read(
      const std::span<std::byte> o_buffer,
      const std::chrono::milliseconds i_timeout) override {
    const auto ready = wait(POLLIN, i_timeout);
    if (!ready) {
      return std::unexpected(ready.error());
    }
    if (m_cancelled) {
      return base::ReadResult{base::READ_STATE_END, 0U};
    }
    if (!*ready) {
      return base::ReadResult{base::READ_STATE_TIMEOUT, 0U};
    }
    const ssize_t count =
        ::recv(m_socket.value(), o_buffer.data(), o_buffer.size(), 0);
    if (count > 0) {
      return base::ReadResult{base::READ_STATE_DATA,
                              static_cast<size_t>(count)};
    }
    if (count == 0 || errno == ECONNRESET) {
      return base::ReadResult{base::READ_STATE_END, 0U};
    }
    if (errno == EINTR || errno == EAGAIN) {
      return base::ReadResult{base::READ_STATE_TIMEOUT, 0U};
    }
    return std::unexpected(systemError("cannot read from the adb server"));
  }

  std::expected<void, base::Error> write(
      const std::span<const std::byte> i_bytes) override {
    std::span<const std::byte> rest = i_bytes;
    while (!rest.empty()) {
      const auto ready = wait(POLLOUT, WRITE_WAIT);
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
      const ssize_t count =
          ::send(m_socket.value(), rest.data(), rest.size(), SEND_FLAGS);
      if (count < 0) {
        if (errno == EINTR || errno == EAGAIN) {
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
      const std::byte byte{};
      // It cannot fail in a way that anything could be done about.
      [[maybe_unused]] const ssize_t written =
          ::write(m_wakeWrite.value(), &byte, 1U);
    }
  }

 private:
  // Whether the socket became ready for i_event in time. Also false when
  // cancelled.
  std::expected<bool, base::Error> wait(
      const int16_t i_event, const std::chrono::milliseconds i_timeout) {
    std::array<pollfd, 2U> watched{pollfd{m_socket.value(), i_event, 0},
                                   pollfd{m_wakeRead.value(), POLLIN, 0}};
    const auto timeout = static_cast<int32_t>(std::clamp<int64_t>(
        i_timeout.count(), 0, std::numeric_limits<int32_t>::max()));
    const int32_t count = ::poll(watched.data(), watched.size(), timeout);
    if (count < 0 && errno != EINTR) {
      return std::unexpected(systemError("cannot wait for the adb server"));
    }
    return count > 0 && watched[0].revents != 0;
  }

  Descriptor m_socket;
  Descriptor m_wakeRead;
  Descriptor m_wakeWrite;
  std::atomic<bool> m_cancelled{false};
};

}  // namespace

SocketTransport::SocketTransport(const uint16_t i_port) : m_port(i_port) {}

std::expected<std::unique_ptr<adb::Stream>, base::Error>
SocketTransport::open() {
  Descriptor connection(::socket(AF_INET, SOCK_STREAM, 0));
  if (connection.value() < 0) {
    return std::unexpected(systemError("cannot make a socket"));
  }
#ifdef SO_NOSIGPIPE
  // A write to a closed connection gives an error instead of ending the app.
  const int32_t on = 1;
  ::setsockopt(connection.value(), SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#endif
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(m_port);
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  // connect takes every kind of address through this one type.
  if (::connect(connection.value(), reinterpret_cast<const sockaddr*>(&address),
                sizeof(address)) != 0) {
    return std::unexpected(systemError("cannot connect to the adb server"));
  }

  std::array<int32_t, 2U> ends{-1, -1};
  if (::pipe(ends.data()) != 0) {
    return std::unexpected(systemError("cannot make a pipe"));
  }
  IV_LOG_DEBUG("connected to the adb server on port {}", m_port);
  return std::make_unique<SocketStream>(
      std::move(connection), Descriptor(ends[0]), Descriptor(ends[1]));
}

}  // namespace iv::platform
