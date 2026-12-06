#pragma once

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

#include "iv/ports/Executor.h"

namespace iv::logcat {

// An Executor that runs each task as it is posted, on the thread that posts
// it, for tests. While held, it keeps the tasks instead, until release.
class InlineExecutor final : public ports::Executor {
 public:
  void post(std::unique_ptr<ports::Task> i_task) override {
    {
      const std::lock_guard lock(m_mutex);
      if (m_held) {
        m_waiting.push_back(std::move(i_task));
        m_changed.notify_all();
        return;
      }
    }
    i_task->run();
  }

  // From now on, tasks wait.
  void hold() {
    const std::lock_guard lock(m_mutex);
    m_held = true;
  }

  // Waits until at least i_count tasks wait. False after i_timeout.
  bool waitForWaiting(const size_t i_count,
                      const std::chrono::milliseconds i_timeout) {
    std::unique_lock lock(m_mutex);
    return m_changed.wait_for(lock, i_timeout,
                              [&] { return m_waiting.size() >= i_count; });
  }

  size_t waitingCount() {
    const std::lock_guard lock(m_mutex);
    return m_waiting.size();
  }

  // Runs the tasks that wait, and every later one as it is posted.
  void release() {
    std::vector<std::unique_ptr<ports::Task>> waiting;
    {
      const std::lock_guard lock(m_mutex);
      m_held = false;
      waiting.swap(m_waiting);
    }
    for (const std::unique_ptr<ports::Task>& task : waiting) {
      task->run();
    }
  }

 private:
  std::mutex m_mutex;
  std::condition_variable m_changed;
  std::vector<std::unique_ptr<ports::Task>> m_waiting;
  bool m_held = false;
};

}  // namespace iv::logcat
