#pragma once

#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

#include "iv/ports/Executor.h"

namespace iv::logcat {

// An Executor that runs nothing by itself, for tests: the test chooses which
// waiting task runs next, on its own thread.
class ManualExecutor final : public ports::Executor {
 public:
  void post(std::unique_ptr<ports::Task> i_task) override {
    m_tasks.push_back(std::move(i_task));
  }

  size_t waitingCount() const { return m_tasks.size(); }

  // The waiting task at i_index, to see what it is.
  const ports::Task& at(const size_t i_index) const {
    return *m_tasks.at(i_index);
  }

  // Runs the waiting task at i_index, counting in posting order.
  void run(const size_t i_index) {
    const auto position =
        m_tasks.begin() + static_cast<std::ptrdiff_t>(i_index);
    const std::unique_ptr<ports::Task> task = std::move(*position);
    m_tasks.erase(position);
    task->run();
  }

 private:
  std::vector<std::unique_ptr<ports::Task>> m_tasks;
};

}  // namespace iv::logcat
