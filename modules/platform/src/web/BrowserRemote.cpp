#include "iv/platform/BrowserRemote.h"

#include <emscripten/em_macros.h>

#include <cstdint>
#include <utility>

extern "C" {

// In BrowserRemote.js.
int32_t ivWebRemoteOffered();
void ivWebRemoteListen(void* i_context);
void ivWebRemoteForget();
void ivWebRemoteSend(const void* i_source, uint32_t i_length);

EMSCRIPTEN_KEEPALIVE void ivWebRemoteReceived(const void* const i_context,
                                              const void* const i_bytes,
                                              const uint32_t i_length) {
  static_cast<const iv::platform::BrowserRemote*>(i_context)->deliver(
      std::span(static_cast<const std::byte*>(i_bytes), i_length));
}

EMSCRIPTEN_KEEPALIVE void ivWebRemoteClosed(const void* const i_context,
                                            const char* const i_why) {
  static_cast<const iv::platform::BrowserRemote*>(i_context)->lose(i_why);
}

}  // extern "C"

namespace iv::platform {

bool BrowserRemote::isOffered() { return ivWebRemoteOffered() != 0; }

BrowserRemote::~BrowserRemote() {
  if (m_listening) {
    ivWebRemoteForget();
  }
}

void BrowserRemote::listen(Received i_received, Closed i_closed) {
  m_received = std::move(i_received);
  m_closed = std::move(i_closed);
  m_listening = true;
  ivWebRemoteListen(this);
}

void BrowserRemote::send(const std::span<const std::byte> i_message) {
  ivWebRemoteSend(i_message.data(), static_cast<uint32_t>(i_message.size()));
}

void BrowserRemote::deliver(const std::span<const std::byte> i_message) const {
  if (m_received) {
    m_received(i_message);
  }
}

void BrowserRemote::lose(const std::string& i_why) const {
  if (m_closed) {
    m_closed(i_why);
  }
}

}  // namespace iv::platform
