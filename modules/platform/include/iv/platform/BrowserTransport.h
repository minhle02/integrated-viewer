#pragma once

#include <emscripten/proxying.h>

#include <chrono>
#include <expected>
#include <memory>

#include "iv/adb/Stream.h"
#include "iv/adb/Transport.h"
#include "iv/base/Error.h"

namespace iv::platform {

// How long the page's host may take. A read has a time limit of its own.
struct BrowserTimes {
  std::chrono::milliseconds open{15000};   // to open a connection
  std::chrono::milliseconds write{10000};  // to take what is written
};

// Streams to an adb server that the page offers, through window.ivAdbHost. How
// they get there is the page's business. Web only.
//
// Only the browser's main thread can reach the page's object, so every call
// asks that thread. open, read and write sleep until it has answered: they must
// be made on other threads, and the main thread must never wait for those.
//
// A write that the host has not taken in time fails, and closes its stream.
// cancel ends one that is waiting, too.
class BrowserTransport final : public adb::Transport {
 public:
  explicit BrowserTransport(const BrowserTimes& i_times);

  // Whether the page offers devices, that is, whether it has set
  // window.ivAdbHost.
  static bool isOffered();

  // The streams must not outlive this object.
  std::expected<std::unique_ptr<adb::Stream>, base::Error> open() override;

 private:
  BrowserTimes m_times;
  emscripten::ProxyingQueue m_queue;  // takes calls to the main thread
};

}  // namespace iv::platform
