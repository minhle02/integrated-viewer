#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "iv/io/DeviceFeature.h"
#include "iv/io/Outbox.h"
#include "iv/io/Router.h"
#include "iv/ports/ShellLink.h"
#include "iv/terminal/api/Shell.h"
#include "iv/terminal/core/Feed.h"
#include "iv/terminal/session/ShellTimes.h"
#include "iv/terminal/session/ShellUpdate.h"

namespace iv::terminal {

// Runs the shell of a device: a ShellUpdate on the device loop. What the shell
// writes goes into the feed, on the loop's thread. One shell runs at a time,
// and a start ends the one before. No call waits.
class ShellService final : public Shell {
 public:
  // Adds the shell to the router: before the loop starts, or on the loop's
  // thread. The loop must stop before this object ends. The feed must outlive
  // this object. i_wake is called when events or output are waiting, on any
  // thread. It must not throw.
  ShellService(io::Router& o_router, Feed& o_feed, std::function<void()> i_wake,
               const ShellTimes& i_times = {});
  ShellService(const ShellService&) = delete;
  ShellService& operator=(const ShellService&) = delete;
  ShellService(ShellService&&) = delete;
  ShellService& operator=(ShellService&&) = delete;
  ~ShellService() override;

  void start(const ShellRequest& i_request) override;
  void stop() override;
  void write(std::string i_bytes) override;
  void resize(const uint16_t i_cols, const uint16_t i_rows) override;
  void restartAdbd(const std::string& i_serial, const ports::AdbdUser i_user,
                   const uint64_t i_ticket) override;
  std::vector<ShellEvent> drain() override;

 private:
  // Takes the news of the shell. On the loop's thread.
  void publish();

  io::Router& m_router;
  Feed& m_feed;
  std::function<void()> m_wake;

  std::mutex m_mutex;  // of the events
  std::vector<ShellEvent> m_events;

  io::Outbox<ShellNews> m_news;
  io::FeatureHandle<ShellUpdate> m_shell;
};

}  // namespace iv::terminal
