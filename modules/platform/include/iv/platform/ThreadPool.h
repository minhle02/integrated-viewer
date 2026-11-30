#pragma once

#include <array>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <thread>
#include <vector>

#include "iv/ports/Executor.h"

namespace iv::platform {

// An Executor with its own threads. Higher priorities start first, and tasks of
// the same priority start in the order they were posted.
class ThreadPool final : public ports::Executor {
 public:
  // i_threadCount must not be 0.
  explicit ThreadPool(const uint32_t i_threadCount);
  ThreadPool(const ThreadPool&) = delete;
  ThreadPool& operator=(const ThreadPool&) = delete;
  ~ThreadPool() override;

  // After shutdown, the task is destroyed without running.
  void post(std::unique_ptr<ports::Task> i_task) override;

  // Destroys the waiting tasks, lets the running ones finish and joins the
  // threads. Safe to call again. Must not be called from a task of this pool.
  void shutdown();

 private:
  using Queue = std::deque<std::unique_ptr<ports::Task>>;
  using Queues = std::array<Queue, ports::TASK_PRIORITY_MAX>;

  // What each thread does until it is asked to stop.
  void work(const std::stop_token& i_stop);

  // The queue to take from next, or nullptr if no task is waiting. The caller
  // holds m_mutex.
  Queue* nextQueue();

  std::mutex m_mutex;
  std::condition_variable_any m_wake;
  std::optional<Queues> m_queues{std::in_place};  // empty after shutdown
  std::vector<std::jthread> m_threads;  // last, so it is destroyed first
};

}  // namespace iv::platform
