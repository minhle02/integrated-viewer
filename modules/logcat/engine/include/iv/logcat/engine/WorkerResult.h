#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/engine/FileSetReader.h"
#include "iv/logcat/engine/FilteredBlock.h"
#include "iv/logcat/engine/ReadBuffer.h"
#include "iv/logcat/engine/RowReader.h"

// What a task sends back to its run. A task posts exactly one of these. The
// reader and the buffer it was given come back with it, so holding one shows
// that no task is using it.

namespace iv::logcat {

class Run;

// A block was read.
struct BlockLoaded {
  std::shared_ptr<Run> run;
  std::unique_ptr<FileSetReader> reader;
  ReadBuffer buffer;  // the block is the first byteCount of its bytes
  size_t byteCount = 0U;
  uint32_t fileIndex = 0U;
  uint64_t fileSize = 0U;
  uint64_t offset = 0U;  // where the block starts in the file
};

// A file cannot be opened or read.
struct ReadFailed {
  std::shared_ptr<Run> run;
  std::unique_ptr<FileSetReader> reader;
  ReadBuffer buffer;
  FileError error;
};

// There is nothing left to read.
struct ReadDone {
  std::shared_ptr<Run> run;
};

// A block was parsed.
struct BlockParsed {
  std::shared_ptr<Run> run;
  uint64_t number = 0U;  // position of the block in the load, from 0
  ReadBuffer buffer;
  uint64_t fileSize = 0U;
  FilteredBlock block;  // its first line number is not set yet
};

// Rows were read for a fetch.
struct RowsRead {
  std::shared_ptr<Run> run;
  std::unique_ptr<RowReader> reader;
  RowSelection selection;
  RowBatch batch;
};

// A task could not do its work at all, such as for lack of memory.
struct LoadFailed {
  std::shared_ptr<Run> run;
  base::Error error;
};

using WorkerResult = std::variant<BlockLoaded, ReadFailed, ReadDone,
                                  BlockParsed, RowsRead, LoadFailed>;

}  // namespace iv::logcat
