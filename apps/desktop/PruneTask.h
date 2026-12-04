#pragma once

#include "iv/ports/Executor.h"
#include "iv/ports/TempFileStore.h"

namespace iv::desktop {

// Deletes the captures last written more than 3 days ago. The app runs it once,
// at the start, on its pool, so that the window does not wait for it.
class PruneTask final : public ports::Task {
 public:
  // i_captures must outlive the task.
  explicit PruneTask(ports::TempFileStore& i_captures);

  ports::TaskPriority priority() const override;
  void run() noexcept override;

 private:
  ports::TempFileStore& m_captures;
};

}  // namespace iv::desktop
