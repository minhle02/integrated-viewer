#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

#include "BlockRereader.h"
#include "BlockScanner.h"
#include "LayerSet.h"
#include "LayeredBlock.h"
#include "ReadBuffer.h"
#include "RowReader.h"
#include "UnitSource.h"
#include "cache/BlockCodec.h"
#include "cache/CacheCheck.h"
#include "cache/CacheWriter.h"
#include "iv/base/Error.h"
#include "iv/logcat/api/Panel.h"

// What a task sends back to its owner, which is a run. A task posts exactly one
// of these. The reader and the buffer it was given come back with it, so
// holding one shows that no task is using it.

namespace iv::logcat {

class Run;

// A file's cache was checked.
struct FileChecked {
  std::shared_ptr<Run> owner;
  uint32_t fileIndex = 0U;
  FileCheck check;
};

// A unit was read: a block of text, or of the cache.
struct UnitRead {
  std::shared_ptr<Run> owner;
  std::unique_ptr<UnitSource> reader;
  ReadBuffer buffer;  // the unit is the first byteCount of its bytes
  size_t byteCount = 0U;
  uint32_t fileIndex = 0U;
  uint64_t fileSize = 0U;
  uint64_t offset = 0U;  // where the block starts in the file
  std::shared_ptr<const BlockRecord> packed;  // for a block of the cache
  bool endsFile = false;
  bool tail = false;  // the open tail of a capture
};

// A file cannot be opened or read.
struct ReadFailed {
  std::shared_ptr<Run> owner;
  std::unique_ptr<UnitSource> reader;
  ReadBuffer buffer;
  FileError error;
};

// There is nothing to read now: ever, unless the reader waits for more.
struct ReadDone {
  std::shared_ptr<Run> owner;
  std::unique_ptr<UnitSource> reader;
  ReadBuffer buffer;
};

// A block was parsed or decoded, and every layer evaluated.
struct BlockParsed {
  std::shared_ptr<Run> owner;
  uint64_t number = 0U;  // position of the block in the load, from 0
  ReadBuffer buffer;
  uint64_t fileSize = 0U;
  LayeredBlock block;  // its first line number is not set yet
  // For a block of text whose file has a cache being written: the block, to
  // be written before it is added.
  std::optional<EncodedBlock> encoded;
  bool endsFile = false;  // it reaches the end of its file
  bool tail = false;      // the open tail of a capture
};

// A block was written to its file's cache, or could not be.
struct BlockWritten {
  std::shared_ptr<Run> owner;
  uint64_t number = 0U;
  uint32_t fileIndex = 0U;
  std::unique_ptr<CacheWriter> writer;
  // Where it is in the cache, or why it could not be written, which ends the
  // cache of the file.
  std::expected<BlockRecord, base::Error> record;
  bool sealed = false;  // the cache was sealed after it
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

// A block was scanned, or could not be read.
struct BlockScanned {
  std::shared_ptr<Run> owner;
  std::unique_ptr<BlockScanner> scanner;
  std::expected<BlockScan, base::Error> scan;
};

// A task of a scan could not do its work at all.
struct ScanFailed {
  std::shared_ptr<Run> owner;
  base::Error error;
};

using WorkerResult =
    std::variant<FileChecked, UnitRead, ReadFailed, ReadDone, BlockParsed,
                 BlockWritten, RowsRead, LoadFailed, RecheckRead,
                 RecheckReadFailed, BlockRechecked, RecheckFailed, BlockScanned,
                 ScanFailed>;

}  // namespace iv::logcat
