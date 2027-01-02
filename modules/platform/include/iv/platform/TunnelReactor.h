#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "iv/base/Clock.h"
#include "iv/platform/TunnelFrames.h"
#include "iv/ports/Reactor.h"

namespace iv::platform {

// A reactor whose channels to the adb server can go to a remote one instead,
// and which has the channels to the helper of the mirrors. Each goes through a
// helper: a process channel of the reactor that it wraps, on whose input and
// output it speaks the frames of TunnelFrames. One helper can serve both. All
// else goes to the wrapped reactor as it is.
class TunnelReactor final : public ports::Reactor, private ports::IoSink {
 public:
  // The most bytes of one write and of one receive.
  static constexpr size_t PIECE = size_t{64U} * 1024U;

  explicit TunnelReactor(std::unique_ptr<ports::Reactor> i_inner);
  TunnelReactor(const TunnelReactor&) = delete;
  TunnelReactor& operator=(const TunnelReactor&) = delete;
  TunnelReactor(TunnelReactor&&) = delete;
  TunnelReactor& operator=(TunnelReactor&&) = delete;
  ~TunnelReactor() override = default;

  void wait(std::optional<base::Clock::time_point> i_deadline) override;
  void wake() override;

  void setSink(ports::IoSink& i_sink) override;
  void open(ports::ChannelKey i_channel, const ports::Endpoint& i_to) override;
  void send(ports::ChannelKey i_channel,
            std::vector<std::byte> i_bytes) override;
  void closeInput(ports::ChannelKey i_channel) override;
  void pauseRead(ports::ChannelKey i_channel) override;
  void resumeRead(ports::ChannelKey i_channel) override;
  void close(ports::ChannelKey i_channel) override;
  void useAdb(bool i_remote) override;
  void serveAdbFrom(ports::ChannelKey i_helper) override;
  void serveMirrorsFrom(std::optional<ports::ChannelKey> i_helper) override;

 private:
  // A process that serves, or did, and still runs: its output stays frames.
  struct Helper {
    ports::ChannelKey key;
    TunnelFrames frames;
  };

  // A channel to the helper of the mirrors.
  struct Mirror {
    ports::ChannelKey key;
    uint32_t number = 0U;  // of the frames
  };

  // A channel to the remote adb server.
  struct Remote {
    ports::ChannelKey key;
    uint32_t number = 0U;  // of the frames
    bool opened = false;
    bool paused = false;
    bool receiving = false;  // a receive has no reply yet
    bool writing = false;    // a write has no reply yet
    std::deque<std::vector<std::byte>> out;
    size_t outTaken = 0U;  // of out.front()
    // Bytes that came while paused.
    std::vector<std::byte> held;
  };

  // From the wrapped reactor.
  void deliver(ports::IoEvent i_event) override;

  Helper* findHelper(ports::ChannelKey i_channel);
  // The helper of the key. A new one gets the hello.
  void greet(ports::ChannelKey i_helper);
  // The bytes of a helper's output.
  void read(ports::ChannelKey i_helper, std::span<const std::byte> i_bytes);
  Remote* find(ports::ChannelKey i_channel);
  Mirror* findMirror(ports::ChannelKey i_channel);
  void take(ports::ChannelKey i_helper, TunnelFrame&& i_frame);
  void request(TunnelKind i_kind, uint32_t i_number,
               std::span<const std::byte> i_payload = {});
  // Asks for the next bytes, if the channel reads and none is asked for.
  void receive(Remote& o_channel);
  // Writes the next piece that waits, if no write is in flight.
  void write(Remote& o_channel);
  // An event for the sink, at the next wait.
  void queue(ports::IoEvent i_event);
  void erase(uint32_t i_number);
  // No helper serves adb any more: each remote channel closes, with the
  // reason.
  void dropAdb(const std::string& i_why);
  // The same for the mirrors.
  void dropMirrors(const std::string& i_why);
  // The process of a helper is gone, or sends no frames.
  void loseHelper(ports::ChannelKey i_helper, const std::string& i_why);

  std::unique_ptr<ports::Reactor> m_inner;
  ports::IoSink* m_sink = nullptr;
  bool m_remote = false;
  std::vector<Helper> m_helpers;
  std::optional<ports::ChannelKey> m_adbHelper;
  std::optional<ports::ChannelKey> m_mirrorHelper;
  std::vector<Remote> m_channels;
  std::vector<Mirror> m_mirrors;
  // The open channels to the adb server of this machine.
  std::vector<ports::ChannelKey> m_local;
  std::deque<ports::IoEvent> m_pending;
  uint32_t m_lastNumber = 0U;
};

}  // namespace iv::platform
