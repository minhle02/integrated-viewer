#pragma once

// The tasks of a run, other than RowTask.

#include <cstddef>
#include <cstdint>
#include <memory>

#include "BlockRereader.h"
#include "BlockSource.h"
#include "EngineTask.h"
#include "LayerSet.h"
#include "LayeredBlock.h"
#include "ReadBuffer.h"
#include "WorkerResult.h"

namespace iv::logcat {

using RunTask = EngineTask<Run, LoadFailed>;
using RecheckBase = EngineTask<Run, RecheckFailed>;

// Reads the next block.
class ReadTask final : public RunTask {
 public:
  ReadTask(std::shared_ptr<Looper> i_looper, std::shared_ptr<Run> i_run,
           std::unique_ptr<BlockSource> i_reader, ReadBuffer i_buffer);

  ports::TaskPriority priority() const override;

 private:
  WorkerResult work() override;

  std::unique_ptr<BlockSource> m_reader;
  ReadBuffer m_buffer;
};

// Indexes one block and evaluates every layer on it.
class ParseTask final : public RunTask {
 public:
  // i_block is the result of the read. Its reader has been taken out.
  // i_number is the position of the block in the load, from 0. The filters of
  // i_layers are compiled into the block's buffer if it has not got them yet.
  ParseTask(std::shared_ptr<Looper> i_looper, const uint64_t i_number,
            BlockLoaded i_block, std::shared_ptr<const LayerSet> i_layers);

  ports::TaskPriority priority() const override;

 private:
  WorkerResult work() override;

  uint64_t m_number;
  BlockLoaded m_block;
  std::shared_ptr<const LayerSet> m_layers;
};

// Reads one block again.
class RecheckReadTask final : public RecheckBase {
 public:
  // i_block is the block at position i_index of the run, which i_layers will
  // make current.
  RecheckReadTask(std::shared_ptr<Looper> i_looper, std::shared_ptr<Run> i_run,
                  std::unique_ptr<BlockRereader> i_reader, ReadBuffer i_buffer,
                  const size_t i_index,
                  std::shared_ptr<const LayeredBlock> i_block,
                  std::shared_ptr<const LayerSet> i_layers);

  ports::TaskPriority priority() const override;

 private:
  WorkerResult work() override;

  std::unique_ptr<BlockRereader> m_reader;
  ReadBuffer m_buffer;
  size_t m_index;
  std::shared_ptr<const LayeredBlock> m_block;
  std::shared_ptr<const LayerSet> m_layers;
};

// Evaluates the stale layers of a block that was read again.
class RecheckTask final : public RecheckBase {
 public:
  // i_read is the result of the read. Its reader has been taken out.
  RecheckTask(std::shared_ptr<Looper> i_looper, RecheckRead i_read);

  ports::TaskPriority priority() const override;

 private:
  WorkerResult work() override;

  RecheckRead m_read;
};

}  // namespace iv::logcat
