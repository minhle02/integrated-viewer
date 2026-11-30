#include "iv/platform/ThreadPool.h"

#include <algorithm>
#include <cassert>
#include <utility>

namespace iv::platform {

ThreadPool::ThreadPool(const uint32_t i_threadCount) {
  assert(i_threadCount > 0U);
  m_threads.reserve(i_threadCount);
  for (uint32_t index = 0U; index < i_threadCount; ++index) {
    m_threads.emplace_back(
        [this](const std::stop_token& i_stop) { work(i_stop); });
  }
}

ThreadPool::~ThreadPool() { shutdown(); }

void ThreadPool::post(std::unique_ptr<ports::Task> i_task) {
  assert(i_task);
  const ports::TaskPriority priority = i_task->priority();
  assert(priority < ports::TASK_PRIORITY_MAX);
  {
    const std::lock_guard lock(m_mutex);
    if (!m_queues) {
      return;
    }
    (*m_queues)[priority].push_back(std::move(i_task));
  }
  m_wake.notify_one();
}

void ThreadPool::shutdown() {
  std::optional<Queues> dropped;
  {
    const std::lock_guard lock(m_mutex);
    dropped.swap(m_queues);  // nothing more is added or taken
  }
  dropped.reset();  // destroys the waiting tasks, outside the lock

  for (std::jthread& thread : m_threads) {
    thread.request_stop();
  }
  m_threads.clear();  // joins them
}

void ThreadPool::work(const std::stop_token& i_stop) {
  while (true) {
    std::unique_ptr<ports::Task> task;
    {
      std::unique_lock lock(m_mutex);
      Queue* queue = nullptr;
      // Returns false once a stop is requested and nothing is waiting.
      if (!m_wake.wait(lock, i_stop, [this, &queue] {
            queue = nextQueue();
            return queue != nullptr;
          })) {
        return;
      }
      task = std::move(queue->front());
      queue->pop_front();
    }
    task->run();
  }
}

ThreadPool::Queue* ThreadPool::nextQueue() {
  if (!m_queues) {
    return nullptr;
  }
  const auto found = std::ranges::find_if(
      *m_queues, [](const Queue& i_queue) { return !i_queue.empty(); });
  return found == m_queues->end() ? nullptr : &*found;
}

}  // namespace iv::platform
