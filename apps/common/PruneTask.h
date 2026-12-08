#pragma once

#include <chrono>

#include "iv/ports/Executor.h"
#include "iv/ports/TempFileStore.h"

namespace iv::apps {

// Deletes the files of a store last written longer ago than it is kept: the
// captures, 3 days. An app runs it once,
// at the start, on its pool, so that the window does not wait for it.
class PruneTask final : public ports::Task {
 public:
  // i_captures must outlive the task. Files are kept 3 days after they were
  // last written, or i_kept if it is given.
  explicit PruneTask(ports::TempFileStore& i_captures,
                     std::chrono::hours i_kept = std::chrono::hours{72});

  ports::TaskPriority priority() const override;
  void run() noexcept override;

 private:
  ports::TempFileStore& m_captures;
  std::chrono::hours m_kept;
};

}  // namespace iv::apps
