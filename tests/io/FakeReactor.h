#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "iv/base/Clock.h"
#include "iv/ports/Reactor.h"

namespace iv::io {

// A reactor with no sockets, for tests: it records what it is asked, and the
// test gives the events of the channels with emit.
class FakeReactor final : public ports::Reactor {
 public:
  void wait(std::optional<base::Clock::time_point>) override {}
  void wake() override { ++wakes; }
  void setSink(ports::IoSink& i_sink) override { m_sink = &i_sink; }

  void open(const ports::ChannelKey i_channel,
            const ports::Endpoint& i_to) override {
    opened.push_back(i_channel);
    endpoints.push_back(i_to);
  }
  void send(const ports::ChannelKey i_channel,
            std::vector<std::byte> i_bytes) override {
    sent.emplace_back(i_channel, std::move(i_bytes));
  }
  void pauseRead(const ports::ChannelKey i_channel) override {
    paused.push_back(i_channel);
  }
  void resumeRead(const ports::ChannelKey i_channel) override {
    resumed.push_back(i_channel);
  }
  void close(const ports::ChannelKey i_channel) override {
    closed.push_back(i_channel);
  }
  void closeInput(const ports::ChannelKey i_channel) override {
    inputClosed.push_back(i_channel);
  }

  // As the reactor's wait would, on the loop's thread.
  void emit(ports::IoEvent i_event) { m_sink->deliver(std::move(i_event)); }

  static std::vector<std::byte> bytes(const std::string& i_text) {
    std::vector<std::byte> out;
    for (const char letter : i_text) {
      out.push_back(static_cast<std::byte>(letter));
    }
    return out;
  }

  static std::string text(const std::vector<std::byte>& i_bytes) {
    std::string out;
    for (const std::byte byte : i_bytes) {
      out.push_back(static_cast<char>(byte));
    }
    return out;
  }

  std::vector<ports::ChannelKey> opened;
  std::vector<ports::Endpoint> endpoints;  // of each open
  std::vector<std::pair<ports::ChannelKey, std::vector<std::byte>>> sent;
  std::vector<ports::ChannelKey> paused;
  std::vector<ports::ChannelKey> resumed;
  std::vector<ports::ChannelKey> closed;
  std::vector<ports::ChannelKey> inputClosed;
  uint32_t wakes = 0U;

 private:
  ports::IoSink* m_sink = nullptr;
};

}  // namespace iv::io
