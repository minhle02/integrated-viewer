#pragma once

#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "iv/ports/ShellLink.h"
#include "iv/terminal/api/Shell.h"
#include "iv/terminal/core/Feed.h"
#include "iv/terminal/session/ShellTimes.h"

namespace iv::terminal {

class ShellSession;

// Runs the shell of a device. What the shell writes goes into the feed, from a
// thread that reads it. Another thread writes the keys and the size. A third
// restarts the device's daemon. All three wait for the device nearly all the
// time, so they are the service's own, not a pool's. One shell runs at a time,
// and a start ends the one before. A start does not wait for it: the new shell
// does.
//
// The destructor ends what runs, and waits for the threads. A restart of adbd
// that waits for the device to go holds it up by at most
// ShellTimes::disconnect.
class ShellService final : public Shell {
 public:
  // The link and the feed must outlive this object. i_wake is called when
  // events or output are waiting, on any thread. It must not throw.
  ShellService(ports::ShellLink& i_link, Feed& i_feed,
               std::function<void()> i_wake, const ShellTimes& i_times = {});
  ~ShellService() override;

  void start(const ShellRequest& i_request) override;
  void stop() override;
  void write(std::string i_bytes) override;
  void resize(const uint16_t i_cols, const uint16_t i_rows) override;
  void restartAdbd(const std::string& i_serial, const ports::AdbdUser i_user,
                   const uint64_t i_ticket) override;
  std::vector<ShellEvent> drain() override;

 private:
  struct Job {
    std::string serial;
    ports::AdbdUser user = ports::ADBD_USER_ROOT;
    uint64_t ticket = 0U;
  };

  void emit(ShellEvent i_event);
  void readerMain(const std::shared_ptr<ShellSession>& i_session);
  void writerMain(const std::shared_ptr<ShellSession>& i_session);
  void daemonMain();
  void runJob(const Job& i_job);
  bool readUser(const std::string& i_serial, bool& o_isRoot);

  ports::ShellLink& m_link;
  Feed& m_feed;
  std::function<void()> m_wake;
  ShellTimes m_times;

  std::mutex m_eventMutex;
  std::vector<ShellEvent> m_events;

  std::mutex m_mutex;  // of the session and the daemon's jobs
  std::shared_ptr<ShellSession> m_session;
  std::condition_variable m_jobCv;
  std::deque<Job> m_jobs;
  bool m_closing = false;
  std::thread m_daemon;  // starts at the first job
};

}  // namespace iv::terminal
