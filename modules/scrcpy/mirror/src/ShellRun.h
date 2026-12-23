#pragma once

#include <chrono>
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
// A command that was given with enqueueExec is not logged: its output, or why
// it has none, is the event ShellDone. It is apart from the mirror, and tells
// no other event.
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
  // As enqueue, but the answer is told as ShellDone with i_ticket. The command
  // has i_time from the moment that it starts to run: a long wait in the queue
  // does not count. A command that is dropped at the end of this object has no
  // answer.
  void enqueueExec(std::string i_serial, std::string i_command,
                   uint64_t i_ticket, std::chrono::milliseconds i_time);

 private:
  struct Command {
    std::string serial;
    std::string text;
    bool reads = false;  // an answer is wanted
    uint64_t ticket = 0U;
    std::chrono::milliseconds time{0};  // of a command that reads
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
