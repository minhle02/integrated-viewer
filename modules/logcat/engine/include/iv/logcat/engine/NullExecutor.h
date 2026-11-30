#pragma once

#include <memory>

#include "iv/ports/Executor.h"

namespace iv::logcat {

// Destroys every task without running it, so that a load stops making work.
class NullExecutor final : public ports::Executor {
 public:
  void post(std::unique_ptr<ports::Task> /*i_task*/) override {}
};

}  // namespace iv::logcat
