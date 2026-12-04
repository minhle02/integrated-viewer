#pragma once

#include <emscripten/proxying.h>

#include <expected>
#include <memory>

#include "iv/adb/Stream.h"
#include "iv/adb/Transport.h"
#include "iv/base/Error.h"

namespace iv::platform {

// Streams to an adb server that the page offers, through window.ivAdbHost. How
// they get there is the page's business. Web only.
//
// Only the browser's main thread can reach the page's object, so every call
// asks that thread. open, read and write sleep until it has answered: they must
// be made on other threads, and the main thread must never wait for those.
class BrowserTransport final : public adb::Transport {
 public:
  // Whether the page offers devices, that is, whether it has set
  // window.ivAdbHost.
  static bool isOffered();

  // The streams must not outlive this object.
  std::expected<std::unique_ptr<adb::Stream>, base::Error> open() override;

 private:
  emscripten::ProxyingQueue m_queue;  // takes calls to the main thread
};

}  // namespace iv::platform
