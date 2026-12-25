#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <variant>
#include <vector>

#include "iv/base/Clock.h"
#include "iv/platform/PollReactor.h"
#include "iv/ports/Reactor.h"

namespace iv::platform {
namespace {

using std::chrono::milliseconds;

constexpr ports::ChannelKey KEY{1U, 1U};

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

  void send(const std::string_view i_text) {
    size_t sent = 0U;
    while (sent < i_text.size()) {
      const ssize_t count =
          ::send(m_connection, i_text.data() + sent, i_text.size() - sent, 0);
      REQUIRE(count > 0);
      sent += static_cast<size_t>(count);
    }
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

class Recorder final : public ports::IoSink {
 public:
  void deliver(ports::IoEvent i_event) override {
    events.push_back(std::move(i_event));
  }

  template <class Event>
  size_t count() const {
    size_t found = 0U;
    for (const ports::IoEvent& event : events) {
      found += std::holds_alternative<Event>(event) ? 1U : 0U;
    }
    return found;
  }

  std::string received() const {
    std::string text;
    for (const ports::IoEvent& event : events) {
      if (const auto* const bytes = std::get_if<ports::Received>(&event)) {
        for (const std::byte byte : bytes->bytes) {
          text.push_back(static_cast<char>(byte));
        }
      }
    }
    return text;
  }

  std::vector<ports::IoEvent> events;
};

std::vector<std::byte> bytesOf(const std::string_view i_text) {
  std::vector<std::byte> bytes;
  for (const char letter : i_text) {
    bytes.push_back(static_cast<std::byte>(letter));
  }
  return bytes;
}

// Waits on the reactor until the condition holds, for at most 10 s.
void pumpUntil(PollReactor& o_reactor, const std::function<bool()>& i_done) {
  const base::Clock::time_point limit =
      base::Clock::now() + std::chrono::seconds(10);
  while (!i_done()) {
    REQUIRE(base::Clock::now() < limit);
    o_reactor.wait(base::Clock::now() + milliseconds(50));
  }
}

// Waits on the reactor for a while, whatever comes.
void pumpFor(PollReactor& o_reactor, const milliseconds i_time) {
  const base::Clock::time_point until = base::Clock::now() + i_time;
  while (base::Clock::now() < until) {
    o_reactor.wait(until);
  }
}

struct Rig {
  Rig() : reactor(PollReactor::make(listener.port()).value()) {
    reactor->setSink(recorder);
  }

  Listener listener;
  Recorder recorder;
  std::unique_ptr<PollReactor> reactor;
};

TEST_CASE("PollReactor opens a channel, sends and receives") {
  Rig rig;
  rig.reactor->open(KEY, ports::AdbServer{});
  rig.reactor->send(KEY, bytesOf("early"));  // waits for the connection
  pumpUntil(*rig.reactor,
            [&] { return rig.recorder.count<ports::Opened>() == 1U; });
  rig.listener.accept();

  pumpUntil(*rig.reactor,
            [&] { return rig.recorder.count<ports::Sent>() == 1U; });
  CHECK(rig.listener.receive(5U) == "early");
  rig.reactor->send(KEY, bytesOf("hello"));
  pumpUntil(*rig.reactor,
            [&] { return rig.recorder.count<ports::Sent>() == 2U; });
  CHECK(rig.listener.receive(5U) == "hello");

  rig.listener.send("world");
  pumpUntil(*rig.reactor, [&] { return rig.recorder.received() == "world"; });
  CHECK(std::holds_alternative<ports::Opened>(rig.recorder.events.front()));
}

TEST_CASE("PollReactor reports the end of the other side") {
  Rig rig;
  rig.reactor->open(KEY, ports::AdbServer{});
  rig.listener.accept();
  rig.listener.send("last");
  rig.listener.closeConnection();

  pumpUntil(*rig.reactor,
            [&] { return rig.recorder.count<ports::Closed>() == 1U; });

  CHECK(rig.recorder.received() == "last");
  const auto& closed = std::get<ports::Closed>(rig.recorder.events.back());
  CHECK_FALSE(closed.error.has_value());
}

TEST_CASE("PollReactor reports a server that is not there") {
  uint16_t port = 0U;
  {
    const Listener gone;
    port = gone.port();
  }
  Recorder recorder;
  const auto reactor = PollReactor::make(port).value();
  reactor->setSink(recorder);

  reactor->open(KEY, ports::AdbServer{});
  pumpUntil(*reactor, [&] { return recorder.count<ports::Closed>() == 1U; });

  CHECK(recorder.count<ports::Opened>() == 0U);
  CHECK(std::get<ports::Closed>(recorder.events.back()).error.has_value());
}

TEST_CASE("PollReactor gives no event of a channel after it is closed") {
  Rig rig;
  rig.reactor->open(KEY, ports::AdbServer{});
  rig.reactor->close(KEY);  // its Opened, if it came at once, goes too

  pumpFor(*rig.reactor, milliseconds(100));

  CHECK(rig.recorder.events.empty());
}

TEST_CASE("PollReactor holds bytes back while reading is paused") {
  Rig rig;
  rig.reactor->open(KEY, ports::AdbServer{});
  pumpUntil(*rig.reactor,
            [&] { return rig.recorder.count<ports::Opened>() == 1U; });
  rig.listener.accept();
  rig.reactor->pauseRead(KEY);
  rig.listener.send("held");

  pumpFor(*rig.reactor, milliseconds(100));
  CHECK(rig.recorder.received().empty());

  rig.reactor->resumeRead(KEY);
  pumpUntil(*rig.reactor, [&] { return rig.recorder.received() == "held"; });
}

TEST_CASE("PollReactor reads a busy channel in pieces") {
  Rig rig;
  rig.reactor->open(KEY, ports::AdbServer{});
  rig.listener.accept();
  const std::string much(PollReactor::READ_PIECE * 3U + 100U, 'x');
  std::thread sender([&] { rig.listener.send(much); });

  pumpUntil(*rig.reactor,
            [&] { return rig.recorder.received().size() == much.size(); });
  sender.join();

  for (const ports::IoEvent& event : rig.recorder.events) {
    if (const auto* const bytes = std::get_if<ports::Received>(&event)) {
      CHECK(bytes->bytes.size() <= PollReactor::READ_PIECE);
    }
  }
  CHECK(rig.recorder.count<ports::Received>() >= 4U);
}

TEST_CASE("PollReactor wakes a wait with no deadline from another thread") {
  Rig rig;
  std::thread waking([&] {
    std::this_thread::sleep_for(milliseconds(20));
    rig.reactor->wake();
  });

  rig.reactor->wait(std::nullopt);  // returns only after the wake

  waking.join();
  SUCCEED();
}

}  // namespace
}  // namespace iv::platform
