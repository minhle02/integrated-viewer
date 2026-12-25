#pragma once

#include "iv/base/Clock.h"
#include "iv/base/Looper.h"
#include "iv/io/DeviceLoop.h"
#include "iv/io/Envelope.h"
#include "iv/io/Router.h"
#include "iv/platform/BrowserReactor.h"
#include "iv/platform/BrowserTimes.h"

namespace iv::platform {

// The device loop of the web, on the browser's main thread. It has no thread
// of its own: the reactor runs it when a message comes, when a timer is due,
// and after each event of a channel. Web only. Make it, use it and end it on
// the main thread.
class BrowserLoop final : public io::DeviceLoop {
 public:
  // A run of the loop gives the main thread back after this long, and asks
  // for another run if messages still wait, so that the page stays smooth.
  static constexpr base::Clock::duration TURN = std::chrono::milliseconds(8);

  explicit BrowserLoop(io::Executors i_executors,
                       const BrowserTimes& i_times = BrowserTimes{});
  // Its channels close without events.
  ~BrowserLoop() override;
  BrowserLoop(const BrowserLoop&) = delete;
  BrowserLoop& operator=(const BrowserLoop&) = delete;
  BrowserLoop(BrowserLoop&&) = delete;
  BrowserLoop& operator=(BrowserLoop&&) = delete;

  io::Router& router() override { return m_router; }
  void start() override;
  void shutdown() override;

 private:
  void run();

  BrowserReactor m_reactor;
  base::Looper<io::Envelope> m_looper;
  io::Router m_router;
};

}  // namespace iv::platform
