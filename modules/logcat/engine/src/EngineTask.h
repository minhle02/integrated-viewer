#pragma once

// What the tasks of runs and searches share. Tasks run on worker threads, so
// they never call into their owner: they only carry it back with their result.

#include <exception>
#include <memory>
#include <utility>

#include "iv/logcat/engine/Looper.h"
#include "iv/logcat/engine/RowReader.h"
#include "iv/logcat/engine/WorkerResult.h"
#include "iv/ports/Executor.h"

namespace iv::logcat {

// A task that posts exactly one result to a looper, also when it fails. Failure
// is the result that says its owner's work could not be done.
template <class Owner, class Failure>
class EngineTask : public ports::Task {
 public:
  void run() noexcept final {
    try {
      try {
        m_looper->post(work());
      } catch (const std::exception& error) {
        m_looper->post(WorkerResult(
            Failure{m_owner, {base::ERROR_CODE_UNKNOWN, error.what()}}));
      }
    } catch (...) {
      std::terminate();  // the failure itself cannot be reported
    }
  }

 protected:
  EngineTask(std::shared_ptr<Looper> i_looper, std::shared_ptr<Owner> i_owner)
      : m_looper(std::move(i_looper)), m_owner(std::move(i_owner)) {}

  const std::shared_ptr<Owner>& owner() const { return m_owner; }

  virtual WorkerResult work() = 0;

 private:
  // Shared, because the task may outlive the engine that made it.
  std::shared_ptr<Looper> m_looper;
  std::shared_ptr<Owner> m_owner;
};

// Reads the rows of a fetch, ahead of any load or search.
template <class Owner, class Failure>
class RowTask final : public EngineTask<Owner, Failure> {
 public:
  RowTask(std::shared_ptr<Looper> i_looper, std::shared_ptr<Owner> i_owner,
          std::unique_ptr<RowReader> i_reader, RowSelection i_selection)
      : EngineTask<Owner, Failure>(std::move(i_looper), std::move(i_owner)),
        m_reader(std::move(i_reader)),
        m_selection(std::move(i_selection)) {}

  ports::TaskPriority priority() const override {
    return ports::TASK_PRIORITY_HIGH;
  }

 private:
  WorkerResult work() override {
    RowBatch batch = m_reader->read(m_selection.locations);
    return RowsReadBy<Owner>{this->owner(), std::move(m_reader),
                             std::move(m_selection), std::move(batch)};
  }

  std::unique_ptr<RowReader> m_reader;
  RowSelection m_selection;
};

}  // namespace iv::logcat
