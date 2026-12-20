#pragma once

#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "MirrorContext.h"
#include "iv/ports/LiveSource.h"

namespace iv::scrcpy {

// Runs shell commands of a device, one after the other, in the order given,
// on a thread of its own. It reads the output of each to the end and logs it.
// It is apart from the mirror, and tells no event.
//
// The destructor drops the commands that wait, cancels the one that runs, and
// waits for the thread.
class ShellRun {
 public:
  explicit ShellRun(const MirrorContext& i_context);
  ShellRun(const ShellRun&) = delete;
  ShellRun& operator=(const ShellRun&) = delete;
  ~ShellRun();

  // Adds a command at the end of the queue. Does not wait.
  void enqueue(std::string i_serial, std::string i_command);

 private:
  struct Command {
    std::string serial;
    std::string text;
  };

  void loop(const std::stop_token& i_stop);
  void runOne(const Command& i_command);
  bool isCancelled();

  MirrorContext m_context;

  std::mutex m_mutex;
  std::condition_variable_any m_changed;
  std::deque<Command> m_queue;
  bool m_cancelled = false;
  std::shared_ptr<ports::LiveSource> m_running;

  std::jthread m_thread;  // last, so that it ends before what it uses
};

}  // namespace iv::scrcpy
