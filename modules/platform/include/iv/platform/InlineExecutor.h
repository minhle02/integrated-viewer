#pragma once

#include <memory>

#include "iv/ports/Executor.h"

namespace iv::platform {

// Runs each task at once, on the thread that posts it. For work that only
// hands data on, such as the packets that the browser decodes on the web's
// main thread.
class InlineExecutor final : public ports::Executor {
 public:
  void post(std::unique_ptr<ports::Task> i_task) override { i_task->run(); }
};

}  // namespace iv::platform
