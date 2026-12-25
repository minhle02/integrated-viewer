#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <exception>
#include <functional>
#include <latch>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

#include "iv/platform/ThreadPool.h"

namespace iv::platform {
namespace {

// A task that calls a function, and can tell when it is destroyed.
class FunctionTask final : public ports::Task {
 public:
  FunctionTask(const ports::TaskPriority i_priority,
               std::function<void()> i_run,
               std::function<void()> i_destroyed = {})
      : m_priority(i_priority),
        m_run(std::move(i_run)),
        m_destroyed(std::move(i_destroyed)) {}
  FunctionTask(const FunctionTask&) = delete;
  FunctionTask& operator=(const FunctionTask&) = delete;
  ~FunctionTask() override {
    if (m_destroyed) {
      call(m_destroyed);
    }
  }

  ports::TaskPriority priority() const override { return m_priority; }
  void run() noexcept override { call(m_run); }

 private:
  static void call(const std::function<void()>& i_function) noexcept {
    try {
      i_function();
    } catch (...) {
      std::terminate();
    }
  }

  ports::TaskPriority m_priority;
  std::function<void()> m_run;
  std::function<void()> m_destroyed;
};

void post(ThreadPool& o_pool, const ports::TaskPriority i_priority,
          std::function<void()> i_run) {
  o_pool.post(std::make_unique<FunctionTask>(i_priority, std::move(i_run)));
}

TEST_CASE("ThreadPool runs every posted task") {
  constexpr uint32_t TASK_COUNT = 200U;
  std::atomic<uint32_t> runCount = 0U;
  std::latch done(TASK_COUNT);
  ThreadPool pool(4U);

  for (uint32_t index = 0U; index < TASK_COUNT; ++index) {
    post(pool, ports::TASK_PRIORITY_NORMAL, [&] {
      ++runCount;
      done.count_down();
    });
  }
  done.wait();

  CHECK(runCount == TASK_COUNT);
}

TEST_CASE("ThreadPool starts higher priorities first, then in posting order") {
  std::latch started(1);
  std::latch release(1);
  std::latch done(6);
  std::vector<uint32_t> order;  // written by the one pool thread
  ThreadPool pool(1U);
  // Holds the thread while the others are queued.
  post(pool, ports::TASK_PRIORITY_LOW, [&] {
    started.count_down();
    release.wait();
  });
  started.wait();

  const auto record = [&](const uint32_t i_number) {
    return [&, i_number] {
      order.push_back(i_number);
      done.count_down();
    };
  };
  post(pool, ports::TASK_PRIORITY_LOW, record(4U));
  post(pool, ports::TASK_PRIORITY_NORMAL, record(2U));
  post(pool, ports::TASK_PRIORITY_HIGH, record(0U));
  post(pool, ports::TASK_PRIORITY_LOW, record(5U));
  post(pool, ports::TASK_PRIORITY_HIGH, record(1U));
  post(pool, ports::TASK_PRIORITY_VIDEO, record(9U));
  release.count_down();
  done.wait();

  CHECK(order == std::vector<uint32_t>{9U, 0U, 1U, 2U, 4U, 5U});
}

TEST_CASE("ThreadPool runs tasks at the same time") {
  constexpr uint32_t THREAD_COUNT = 4U;
  // Each task waits for all the others, so this ends only if all of them run
  // at once.
  std::latch allRunning(THREAD_COUNT);
  std::latch done(THREAD_COUNT);
  ThreadPool pool(THREAD_COUNT);

  for (uint32_t index = 0U; index < THREAD_COUNT; ++index) {
    post(pool, ports::TASK_PRIORITY_NORMAL, [&] {
      allRunning.arrive_and_wait();
      done.count_down();
    });
  }
  done.wait();

  SUCCEED();
}

TEST_CASE("ThreadPool shutdown finishes the running task, drops the rest") {
  std::latch started(1);
  std::latch release(1);
  std::latch dropped(1);
  std::atomic<bool> finished = false;
  std::atomic<bool> queuedRan = false;
  bool finishedAtReturn = false;
  ThreadPool pool(1U);
  post(pool, ports::TASK_PRIORITY_NORMAL, [&] {
    started.count_down();
    release.wait();
    finished = true;
  });
  started.wait();
  pool.post(std::make_unique<FunctionTask>(
      ports::TASK_PRIORITY_HIGH, [&] { queuedRan = true; },
      [&] { dropped.count_down(); }));

  std::thread stopper([&] {
    pool.shutdown();
    finishedAtReturn = finished;
  });
  dropped.wait();  // the queued task is gone while the first one still runs
  release.count_down();
  stopper.join();

  CHECK(finishedAtReturn);
  CHECK_FALSE(queuedRan);
}

TEST_CASE("ThreadPool destroys tasks posted after shutdown") {
  bool ran = false;
  bool destroyed = false;
  ThreadPool pool(2U);
  pool.shutdown();
  pool.shutdown();

  pool.post(std::make_unique<FunctionTask>(
      ports::TASK_PRIORITY_NORMAL, [&] { ran = true; },
      [&] { destroyed = true; }));

  CHECK(destroyed);
  CHECK_FALSE(ran);
}

}  // namespace
}  // namespace iv::platform
