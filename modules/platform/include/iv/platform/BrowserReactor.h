#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "iv/base/Clock.h"
#include "iv/platform/BrowserTimes.h"
#include "iv/ports/Reactor.h"

namespace iv::platform {

// The reactor of the web: channels through the page's window.ivAdbHost. Web
// only. The loop runs on the browser's main thread and never sleeps there, so
// this reactor never waits: wake asks the main thread to run the pump soon,
// and wakeAt asks it to at a time. The page calls the reactor back with the
// events of its channels, and those come to the sink between the pump's runs.
class BrowserReactor final : public ports::Reactor {
 public:
  // Whether the page offers a host of adb. Any thread.
  static bool isOffered();

  explicit BrowserReactor(const BrowserTimes& i_times = BrowserTimes{});
  // On the main thread. Its channels close without events, and the runs of
  // the pump that are asked for do not come. The threads that wake it must
  // be stopped first.
  ~BrowserReactor() override;
  BrowserReactor(const BrowserReactor&) = delete;
  BrowserReactor& operator=(const BrowserReactor&) = delete;
  BrowserReactor(BrowserReactor&&) = delete;
  BrowserReactor& operator=(BrowserReactor&&) = delete;

  // What the main thread runs when the loop has work. Set it once, first.
  void setPump(std::function<void()> i_pump);

  // Runs the pump at the deadline too, unless the deadline changes first.
  void wakeAt(std::optional<base::Clock::time_point> i_deadline);

  // Never called: the web's loop does not sleep.
  void wait(std::optional<base::Clock::time_point> i_deadline) override;
  // Any thread.
  void wake() override;

  // On the main thread.
  void setSink(ports::IoSink& i_sink) override;
  void open(ports::ChannelKey i_channel, const ports::Endpoint& i_to) override;
  void send(ports::ChannelKey i_channel,
            std::vector<std::byte> i_bytes) override;
  void pauseRead(ports::ChannelKey i_channel) override;
  void resumeRead(ports::ChannelKey i_channel) override;
  void close(ports::ChannelKey i_channel) override;

  // From BrowserReactor.js, on the main thread.
  void opened(ports::ChannelKey i_channel);
  void received(ports::ChannelKey i_channel,
                std::span<const std::byte> i_bytes);
  void sent(ports::ChannelKey i_channel);
  void closed(ports::ChannelKey i_channel, const char* i_why);
  void timerFired();

 private:
  // What a run that is asked for finds: the reactor, or null after its end.
  // Only the main thread reads or writes it.
  struct Target {
    BrowserReactor* reactor = nullptr;
  };

  // Runs the pump, on the main thread. i_target is a new shared_ptr<Target>.
  static void run(void* i_target);

  void runPump();
  void deliver(ports::IoEvent i_event);

  BrowserTimes m_times;
  std::shared_ptr<Target> m_target;
  std::function<void()> m_pump;
  ports::IoSink* m_sink = nullptr;
  std::atomic<bool> m_scheduled{false};  // a run of the pump is asked for
  // The ends of channels that could not open here, such as to a process. The
  // next run of the pump gives them.
  std::vector<ports::IoEvent> m_refused;
};

}  // namespace iv::platform
