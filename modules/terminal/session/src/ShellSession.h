#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>

#include "iv/ports/ShellChannel.h"
#include "iv/terminal/api/ShellRequest.h"

namespace iv::terminal {

// One shell, from its start to its end: what its two threads share. The reader
// opens the shell and reads it. The writer sends what waits to be sent.
class ShellSession {
 public:
  // What the writer has to send: bytes first, then the size.
  struct Work {
    std::string bytes;
    std::optional<std::pair<uint16_t, uint16_t>> size;
    std::shared_ptr<ports::ShellChannel> channel;
  };

  explicit ShellSession(ShellRequest i_request);

  const ShellRequest& request() const { return m_request; }

  // Ends the shell, and wakes the threads. A channel that is not open yet is
  // cancelled when it is set.
  void cancel();
  bool cancelled() const;

  // Called by the reader when it has set the channel and when it is done. A
  // null channel clears it.
  void setChannel(std::shared_ptr<ports::ShellChannel> i_channel);

  // The reader is done: the writer ends.
  void finish();

  void enqueue(const std::string& i_bytes);
  void enqueueSize(const uint16_t i_cols, const uint16_t i_rows);

  // Waits for work, and takes it. A size is not given before i_gap has passed
  // since the one before. False when the writer must end.
  bool waitWork(const std::chrono::milliseconds i_gap, Work& o_work);

  // Hands the threads to the session, so that a later shell can wait for them.
  void setThreads(std::thread i_reader, std::thread i_writer);
  // Waits for both threads. It is called once, after cancel.
  void join();

 private:
  const ShellRequest m_request;
  mutable std::mutex m_mutex;
  std::condition_variable m_cv;
  std::shared_ptr<ports::ShellChannel> m_channel;
  std::string m_bytes;
  std::optional<std::pair<uint16_t, uint16_t>> m_size;
  std::chrono::steady_clock::time_point m_lastSize{};
  bool m_cancelled = false;
  bool m_done = false;
  std::thread m_reader;
  std::thread m_writer;
};

}  // namespace iv::terminal
