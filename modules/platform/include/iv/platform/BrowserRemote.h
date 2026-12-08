#pragma once

#include <cstddef>
#include <functional>
#include <span>
#include <string>

#include "iv/ports/ByteLink.h"

namespace iv::platform {

// The connection to an engine that a host runs, as the page's window.ivRemote
// carries it. Web only, main thread only.
//
// window.ivRemote is the page's own: { send(bytes), onReceive(handler),
// onClose(handler), chooseFiles() }. How it reaches the host is the page's to
// choose. There is one per page, so one BrowserRemote at a time.
class BrowserRemote final : public ports::ByteLink {
 public:
  using Received = std::function<void(std::span<const std::byte>)>;
  using Closed = std::function<void(const std::string& i_why)>;

  // Whether the page offers a remote engine. Any thread may call it.
  static bool isOffered();

  BrowserRemote() = default;
  BrowserRemote(const BrowserRemote&) = delete;
  BrowserRemote& operator=(const BrowserRemote&) = delete;
  // From then on, what arrives is dropped.
  ~BrowserRemote() override;

  // From now on, each message that arrives is given to i_received, and a lost
  // connection to i_closed, on the main thread. Call it once.
  void listen(Received i_received, Closed i_closed);

  void send(std::span<const std::byte> i_message) override;

  // From BrowserRemote.js.
  void deliver(std::span<const std::byte> i_message) const;
  void lose(const std::string& i_why) const;

 private:
  Received m_received;
  Closed m_closed;
  bool m_listening = false;
};

}  // namespace iv::platform
