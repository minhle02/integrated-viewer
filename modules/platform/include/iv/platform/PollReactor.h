#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "iv/base/Clock.h"
#include "iv/base/Error.h"
#include "iv/ports/Reactor.h"

namespace iv::platform {

// The reactor of desktop: sockets that do not wait, and one poll for all of
// them and for a wake pair. A wait reads at most READ_PIECE bytes from each
// channel, so that a busy channel does not hold the others back.
class PollReactor final : public ports::Reactor {
 public:
  static constexpr size_t READ_PIECE = size_t{64U} * 1024U;

  // i_adbPort is the port of the adb server on this machine.
  static std::expected<std::unique_ptr<PollReactor>, base::Error> make(
      uint16_t i_adbPort);

  PollReactor(const PollReactor&) = delete;
  PollReactor& operator=(const PollReactor&) = delete;
  ~PollReactor() override;

  void wait(std::optional<base::Clock::time_point> i_deadline) override;
  void wake() override;

  void setSink(ports::IoSink& i_sink) override;
  void open(ports::ChannelKey i_channel, const ports::Endpoint& i_to) override;
  void send(ports::ChannelKey i_channel,
            std::vector<std::byte> i_bytes) override;
  void pauseRead(ports::ChannelKey i_channel) override;
  void resumeRead(ports::ChannelKey i_channel) override;
  void close(ports::ChannelKey i_channel) override;

 private:
  struct Channel {
    ports::ChannelKey key;
    int64_t socket = -1;
    bool connecting = false;
    bool paused = false;
    bool dead = false;  // closed in this wait, to be removed
    std::deque<std::vector<std::byte>> out;
    size_t outTaken = 0U;  // of out.front()
  };

  // i_wake is the reading end and the writing end of a wake pair.
  PollReactor(uint16_t i_adbPort, std::pair<int64_t, int64_t> i_wake);

  Channel* find(ports::ChannelKey i_channel);

  // Writes what waits, until the socket takes no more.
  void flush(Channel& o_channel);
  void readOnce(Channel& o_channel);
  void fail(Channel& o_channel, std::optional<base::Error> i_error);
  // Closes and removes the channels that failed.
  void sweep();
  void deliverPending();

  uint16_t m_adbPort;
  int64_t m_wakeReader;
  int64_t m_wakeWriter;
  ports::IoSink* m_sink = nullptr;
  std::vector<Channel> m_channels;
  std::vector<ports::IoEvent> m_pending;  // to deliver from the next wait
  std::vector<std::byte> m_buffer;
};

}  // namespace iv::platform
