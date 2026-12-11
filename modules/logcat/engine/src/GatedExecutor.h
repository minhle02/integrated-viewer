#pragma once

#include <memory>
#include <utility>

#include "iv/ports/Executor.h"

namespace iv::logcat {

// Passes tasks on until it is stopped. After that it destroys each one without
// running it, so that a load stops making work.
class GatedExecutor final : public ports::Executor {
 public:
  // i_executor must outlive this object, or at least until it is stopped.
  explicit GatedExecutor(ports::Executor& i_executor)
      : m_executor(&i_executor) {}

  void post(std::unique_ptr<ports::Task> i_task) override {
    if (m_executor != nullptr) {
      m_executor->post(std::move(i_task));
    }
  }

  void stop() { m_executor = nullptr; }
  bool stopped() const { return m_executor == nullptr; }

 private:
  ports::Executor* m_executor;
};

}  // namespace iv::logcat
