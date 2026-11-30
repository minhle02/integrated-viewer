#pragma once

// The tasks of a run. They run on worker threads, so they never call into
// their Run: they only carry it back with their result.

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "iv/logcat/core/Filter.h"
#include "iv/logcat/engine/FileSetReader.h"
#include "iv/logcat/engine/Looper.h"
#include "iv/logcat/engine/ReadBuffer.h"
#include "iv/logcat/engine/RowReader.h"
#include "iv/logcat/engine/WorkerResult.h"
#include "iv/ports/Executor.h"

namespace iv::logcat {

// A task that posts exactly one result to a looper, also when it fails.
class RunTask : public ports::Task {
 public:
  void run() noexcept final;

 protected:
  RunTask(std::shared_ptr<Looper> i_looper, std::shared_ptr<Run> i_run);

  const std::shared_ptr<Run>& owner() const { return m_run; }

  virtual WorkerResult work() = 0;

 private:
  // Shared, because the task may outlive the engine that made it.
  std::shared_ptr<Looper> m_looper;
  std::shared_ptr<Run> m_run;
};

// Reads the next block.
class ReadTask final : public RunTask {
 public:
  ReadTask(std::shared_ptr<Looper> i_looper, std::shared_ptr<Run> i_run,
           std::unique_ptr<FileSetReader> i_reader, ReadBuffer i_buffer);

  ports::TaskPriority priority() const override;

 private:
  WorkerResult work() override;

  std::unique_ptr<FileSetReader> m_reader;
  ReadBuffer m_buffer;
};

// Indexes and filters one block.
class ParseTask final : public RunTask {
 public:
  // i_block is the result of the read. Its reader has been taken out.
  // i_filters is compiled into the block's buffer if it has none yet.
  ParseTask(std::shared_ptr<Looper> i_looper, const uint64_t i_number,
            BlockLoaded i_block, std::shared_ptr<const FilterSet> i_filters);

  ports::TaskPriority priority() const override;

 private:
  WorkerResult work() override;

  uint64_t m_number;
  BlockLoaded m_block;
  std::shared_ptr<const FilterSet> m_filters;
};

// Reads the rows of a fetch, ahead of any load.
class RowTask final : public RunTask {
 public:
  RowTask(std::shared_ptr<Looper> i_looper, std::shared_ptr<Run> i_run,
          std::unique_ptr<RowReader> i_reader, RowSelection i_selection);

  ports::TaskPriority priority() const override;

 private:
  WorkerResult work() override;

  std::unique_ptr<RowReader> m_reader;
  RowSelection m_selection;
};

}  // namespace iv::logcat
