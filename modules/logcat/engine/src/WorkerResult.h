#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

#include "BlockRereader.h"
#include "BlockSource.h"
#include "LayerSet.h"
#include "LayeredBlock.h"
#include "ReadBuffer.h"
#include "RowReader.h"
#include "iv/base/Error.h"
#include "iv/logcat/api/Panel.h"

// What a task sends back to its owner, which is a run. A task posts exactly one
// of these. The reader and the buffer it was given come back with it, so
// holding one shows that no task is using it.

namespace iv::logcat {

class Run;

// A block was read.
struct BlockLoaded {
  std::shared_ptr<Run> owner;
  std::unique_ptr<BlockSource> reader;
  ReadBuffer buffer;  // the block is the first byteCount of its bytes
  size_t byteCount = 0U;
  uint32_t fileIndex = 0U;
  uint64_t fileSize = 0U;
  uint64_t offset = 0U;  // where the block starts in the file
};

// A file cannot be opened or read.
struct ReadFailed {
  std::shared_ptr<Run> owner;
  std::unique_ptr<BlockSource> reader;
  ReadBuffer buffer;
  FileError error;
};

// There is nothing to read, now or ever.
struct ReadDone {
  std::shared_ptr<Run> owner;
  std::unique_ptr<BlockSource> reader;
  ReadBuffer buffer;
};

// A block was parsed, and every layer evaluated.
struct BlockParsed {
  std::shared_ptr<Run> owner;
  uint64_t number = 0U;  // position of the block in the load, from 0
  ReadBuffer buffer;
  uint64_t fileSize = 0U;
  LayeredBlock block;  // its first line number is not set yet
};

// Rows were read for a fetch of a panel, at the view it had then.
struct RowsRead {
  std::shared_ptr<Run> owner;
  Panel panel = PANEL_LOG;
  uint64_t view = 0U;
  std::unique_ptr<RowReader> reader;
  RowSelection selection;
  RowBatch batch;
};

// A task of a run could not do its work at all, such as for lack of memory.
struct LoadFailed {
  std::shared_ptr<Run> owner;
  base::Error error;
};

// A block was read again, to evaluate layers on it.
struct RecheckRead {
  std::shared_ptr<Run> owner;
  std::unique_ptr<BlockRereader> reader;
  ReadBuffer buffer;
  size_t index = 0U;  // position of the block in the run, from 0
  std::shared_ptr<const LayeredBlock> block;
  std::shared_ptr<const LayerSet> layers;  // those it is to be checked with
};

// A block cannot be read again.
struct RecheckReadFailed {
  std::shared_ptr<Run> owner;
  std::unique_ptr<BlockRereader> reader;
  ReadBuffer buffer;
  size_t index = 0U;
  std::shared_ptr<const LayeredBlock> block;
  std::shared_ptr<const LayerSet> layers;
  base::Error error;
};

// A block was checked again, with the layers it was given.
struct BlockRechecked {
  std::shared_ptr<Run> owner;
  ReadBuffer buffer;
  size_t index = 0U;
  std::shared_ptr<const LayerSet> layers;
  LayeredBlock block;
};

// A task of the rechecks could not do its work at all, such as for filters that
// do not compile.
struct RecheckFailed {
  std::shared_ptr<Run> owner;
  base::Error error;
};

using WorkerResult =
    std::variant<BlockLoaded, ReadFailed, ReadDone, BlockParsed, RowsRead,
                 LoadFailed, RecheckRead, RecheckReadFailed, BlockRechecked,
                 RecheckFailed>;

}  // namespace iv::logcat
