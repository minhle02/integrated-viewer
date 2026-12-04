#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/engine/BlockSource.h"
#include "iv/logcat/engine/FilteredBlock.h"
#include "iv/logcat/engine/ReadBuffer.h"
#include "iv/logcat/engine/RowReader.h"
#include "iv/logcat/engine/SearchReader.h"

// What a task sends back to its owner, which is a run or a search. A task posts
// exactly one of these. The reader and the buffer it was given come back with
// it, so holding one shows that no task is using it.

namespace iv::logcat {

class Run;
class Search;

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

// A block was parsed.
struct BlockParsed {
  std::shared_ptr<Run> owner;
  uint64_t number = 0U;  // position of the block in the load, from 0
  ReadBuffer buffer;
  uint64_t fileSize = 0U;
  FilteredBlock block;  // its first line number is not set yet
};

// Rows were read for a fetch.
template <class Owner>
struct RowsReadBy {
  std::shared_ptr<Owner> owner;
  std::unique_ptr<RowReader> reader;
  RowSelection selection;
  RowBatch batch;
};
using RowsRead = RowsReadBy<Run>;        // rows of the log
using ResultsRead = RowsReadBy<Search>;  // rows of search results

// A task of a run could not do its work at all, such as for lack of memory.
struct LoadFailed {
  std::shared_ptr<Run> owner;
  base::Error error;
};

// A block of a search was read again.
struct SearchBlockRead {
  std::shared_ptr<Search> owner;
  std::unique_ptr<SearchReader> reader;
  SearchBuffer buffer;
  size_t block = 0U;  // position of the block in the search, from 0
};

// A block of a search cannot be read.
struct SearchReadFailed {
  std::shared_ptr<Search> owner;
  std::unique_ptr<SearchReader> reader;
  SearchBuffer buffer;
  size_t block = 0U;
  base::Error error;
};

// A block was searched.
struct BlockSearched {
  std::shared_ptr<Search> owner;
  SearchBuffer buffer;
  size_t block = 0U;
  FilteredBlock found;  // its rows are the lines found
};

// A task of a search could not do its work at all.
struct SearchFailed {
  std::shared_ptr<Search> owner;
  base::Error error;
};

using WorkerResult =
    std::variant<BlockLoaded, ReadFailed, ReadDone, BlockParsed, RowsRead,
                 LoadFailed, SearchBlockRead, SearchReadFailed, BlockSearched,
                 ResultsRead, SearchFailed>;

}  // namespace iv::logcat
