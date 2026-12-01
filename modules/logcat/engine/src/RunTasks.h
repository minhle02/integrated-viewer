#pragma once

// The tasks of a run, other than RowTask.

#include <cstddef>
#include <cstdint>
#include <memory>

#include "EngineTask.h"
#include "iv/logcat/core/Filter.h"
#include "iv/logcat/engine/FileSetReader.h"
#include "iv/logcat/engine/ReadBuffer.h"
#include "iv/logcat/engine/WorkerResult.h"

namespace iv::logcat {

using RunTask = EngineTask<Run, LoadFailed>;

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

}  // namespace iv::logcat
