#pragma once

#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

#include "iv/base/Clock.h"
#include "iv/ports/Reactor.h"

namespace iv::io {

// A reactor that passes all calls to one that the test owns, for a loop that
// takes its reactor.
class BorrowedReactor final : public ports::Reactor {
 public:
  // i_reactor must outlive this object.
  explicit BorrowedReactor(ports::Reactor& o_reactor) : m_reactor(o_reactor) {}

  void wait(const std::optional<base::Clock::time_point> i_deadline) override {
    m_reactor.wait(i_deadline);
  }
  void wake() override { m_reactor.wake(); }
  void setSink(ports::IoSink& i_sink) override { m_reactor.setSink(i_sink); }
  void open(const ports::ChannelKey i_channel,
            const ports::Endpoint& i_to) override {
    m_reactor.open(i_channel, i_to);
  }
  void send(const ports::ChannelKey i_channel,
            std::vector<std::byte> i_bytes) override {
    m_reactor.send(i_channel, std::move(i_bytes));
  }
  void pauseRead(const ports::ChannelKey i_channel) override {
    m_reactor.pauseRead(i_channel);
  }
  void resumeRead(const ports::ChannelKey i_channel) override {
    m_reactor.resumeRead(i_channel);
  }
  void close(const ports::ChannelKey i_channel) override {
    m_reactor.close(i_channel);
  }

 private:
  ports::Reactor& m_reactor;
};

}  // namespace iv::io
