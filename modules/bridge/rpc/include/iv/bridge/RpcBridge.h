#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "iv/logcat/api/Engine.h"
#include "iv/ports/ByteLink.h"

namespace iv::bridge {

// Gives the app an engine at the other end of a connection, which a host runs.
// Requests are checked here, as an engine in this process checks them, then
// sent as messages of the wire. What comes back is handed in by the link's
// owner, and drained as from any engine. Any thread may call it.
class RpcBridge final : public logcat::Engine {
 public:
  // i_link must outlive this object. i_wake is called when events are waiting,
  // on the thread that handed them in. It must not throw.
  RpcBridge(ports::ByteLink& i_link, std::function<void()> i_wake);

  // Checks the request and sends it. Once the connection is lost, refuses it.
  std::expected<void, logcat::RequestError> post(
      logcat::Request i_request) override;

  std::vector<logcat::Event> drain() override;

  // A message from the engine: a batch of its events, or why it refused a
  // request. Anything else ends the connection, as if it were lost.
  void received(std::span<const std::byte> i_message);

  // The connection is lost. The app is told once, with an EngineError of the
  // newest load, and later requests are refused.
  void closed(const std::string& i_why);

  // Why the connection is lost, or none while it is not.
  std::optional<std::string> lostWhy() const;

 private:
  void close(const std::string& i_why);  // the caller holds m_mutex

  ports::ByteLink& m_link;
  std::function<void()> m_wake;
  mutable std::mutex m_mutex;
  std::vector<logcat::Event> m_events;
  std::optional<std::string> m_lostWhy;  // set: the connection is lost
  // The newest load the app has asked for: loads are numbered from 1, one for
  // each request that starts one.
  uint64_t m_run = 0U;
};

}  // namespace iv::bridge
