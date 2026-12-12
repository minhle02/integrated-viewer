#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "iv/logcat/api/Streamer.h"
#include "iv/ports/ByteLink.h"

namespace iv::bridge {

// Gives the app a Streamer at the other end of a connection, which a host runs:
// its requests are sent as messages of the wire, and what comes back is handed
// in by the link's owner, and drained as from any streamer. Any thread may call
// it.
class RemoteStreamer final : public logcat::Streamer {
 public:
  // i_link must outlive this object. i_wake is called when events are waiting,
  // on the thread that handed them in. It must not throw.
  RemoteStreamer(ports::ByteLink& i_link, std::function<void()> i_wake);

  void start(const std::string& i_serial, const uint64_t i_ticket) override;
  void stop() override;
  void retry() override;
  // Of DeviceList only the newest is kept.
  std::vector<logcat::StreamEvent> drain() override;

  // A message from the streamer: news of the devices, or of a stream. Anything
  // else ends the connection, as if it were lost.
  void received(std::span<const std::byte> i_message);

  // The connection is lost. The app is told once, with a DeviceList that says
  // why, and a stopped stream if one was running. Later requests do nothing.
  void closed(const std::string& i_why);

 private:
  void send(const logcat::StreamRequest& i_request);
  void close(const std::string& i_why);  // the caller holds m_mutex

  ports::ByteLink& m_link;
  std::function<void()> m_wake;
  std::mutex m_mutex;
  std::vector<logcat::StreamEvent> m_events;
  bool m_closed = false;
  // The newest stream asked for, as far as it has been told: gone once it has
  // stopped.
  std::optional<logcat::StreamChanged> m_live;
};

}  // namespace iv::bridge
