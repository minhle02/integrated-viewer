#pragma once

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace iv::platform {

// A server on a free port of this machine, standing in for adb's.
class Listener {
 public:
  Listener() : m_listening(::socket(AF_INET, SOCK_STREAM, 0)) {
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t size = sizeof(address);
    auto* const general = reinterpret_cast<sockaddr*>(&address);
    REQUIRE(::bind(m_listening, general, size) == 0);
    REQUIRE(::listen(m_listening, 4) == 0);
    REQUIRE(::getsockname(m_listening, general, &size) == 0);
    m_port = ntohs(address.sin_port);
  }
  Listener(const Listener&) = delete;
  Listener& operator=(const Listener&) = delete;
  ~Listener() {
    closeConnection();
    ::close(m_listening);
  }

  uint16_t port() const { return m_port; }

  void accept() {
    m_connection = ::accept(m_listening, nullptr, nullptr);
    REQUIRE(m_connection >= 0);
  }

  void send(const std::string_view i_text) { REQUIRE(trySend(i_text)); }

  // As send, but it does not assert, so another thread may call it: Catch2's
  // assertions belong on the test's thread.
  bool trySend(const std::string_view i_text) {
    size_t sent = 0U;
    while (sent < i_text.size()) {
      const ssize_t count =
          ::send(m_connection, i_text.data() + sent, i_text.size() - sent, 0);
      if (count <= 0) {
        return false;
      }
      sent += static_cast<size_t>(count);
    }
    return true;
  }

  // Reads until i_size bytes came.
  std::string receive(const size_t i_size) {
    std::string text;
    std::array<char, 256U> buffer{};
    while (text.size() < i_size) {
      const ssize_t count =
          ::recv(m_connection, buffer.data(), buffer.size(), 0);
      REQUIRE(count > 0);
      text.append(buffer.data(), static_cast<size_t>(count));
    }
    return text;
  }

  void closeConnection() {
    if (m_connection >= 0) {
      ::close(m_connection);
      m_connection = -1;
    }
  }

 private:
  int32_t m_listening;
  int32_t m_connection = -1;
  uint16_t m_port = 0U;
};

}  // namespace iv::platform
