#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <thread>

#include "iv/platform/SocketTransport.h"

namespace iv::platform {
namespace {

constexpr std::chrono::milliseconds SHORT{20};
constexpr std::chrono::milliseconds LONG{10000};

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
    REQUIRE(::listen(m_listening, 1) == 0);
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

  // Takes the connection that was made.
  void accept() {
    m_connection = ::accept(m_listening, nullptr, nullptr);
    REQUIRE(m_connection >= 0);
  }

  void send(const std::string_view i_text) {
    REQUIRE(::send(m_connection, i_text.data(), i_text.size(), 0) ==
            static_cast<ssize_t>(i_text.size()));
  }

  std::string receive() {
    std::array<char, 64U> buffer{};
    const ssize_t count = ::recv(m_connection, buffer.data(), buffer.size(), 0);
    REQUIRE(count >= 0);
    return {buffer.data(), static_cast<size_t>(count)};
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

std::string textOf(const std::span<const std::byte> i_bytes) {
  std::string text;
  for (const std::byte byte : i_bytes) {
    text.push_back(static_cast<char>(byte));
  }
  return text;
}

TEST_CASE("SocketTransport carries bytes both ways until the other side ends") {
  Listener server;
  SocketTransport transport(server.port());
  auto stream = transport.open();
  REQUIRE(stream.has_value());
  server.accept();
  std::array<std::byte, 64U> buffer{};

  const auto nothing = (*stream)->read(buffer, SHORT);
  REQUIRE(nothing.has_value());
  CHECK(nothing->state == base::READ_STATE_TIMEOUT);

  const std::string_view asked = "000chost:version";
  REQUIRE((*stream)->write(std::as_bytes(std::span(asked))).has_value());
  CHECK(server.receive() == asked);

  server.send("OKAY");
  const auto reply = (*stream)->read(buffer, LONG);
  REQUIRE(reply.has_value());
  REQUIRE(reply->state == base::READ_STATE_DATA);
  CHECK(textOf(std::span(buffer).first(reply->size)) == "OKAY");

  server.closeConnection();
  const auto end = (*stream)->read(buffer, LONG);
  REQUIRE(end.has_value());
  CHECK(end->state == base::READ_STATE_END);
}

TEST_CASE("SocketTransport wakes a read that is cancelled") {
  Listener server;
  SocketTransport transport(server.port());
  auto stream = transport.open();
  REQUIRE(stream.has_value());
  server.accept();
  std::array<std::byte, 64U> buffer{};

  std::jthread canceller([&stream] {
    std::this_thread::sleep_for(SHORT);
    (*stream)->cancel();
  });
  const auto woken = (*stream)->read(buffer, LONG);
  canceller.join();
  const auto after = (*stream)->read(buffer, LONG);

  REQUIRE(woken.has_value());
  CHECK(woken->state == base::READ_STATE_END);
  REQUIRE(after.has_value());
  CHECK(after->state == base::READ_STATE_END);
  CHECK_FALSE((*stream)->write(std::span(buffer).first(1U)).has_value());
}

TEST_CASE("SocketTransport says when no server listens") {
  uint16_t port = 0U;
  {
    const Listener gone;
    port = gone.port();
  }
  SocketTransport transport(port);

  const auto stream = transport.open();

  REQUIRE_FALSE(stream.has_value());
  CHECK(stream.error().message.starts_with("cannot connect to the adb server"));
}

}  // namespace
}  // namespace iv::platform
