#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

#include "BlockList.h"
#include "BlockRereader.h"
#include "LayerSet.h"
#include "PanelSet.h"
#include "ReadBuffer.h"
#include "RunContext.h"
#include "WorkerResult.h"
#include "cache/CacheFolders.h"
#include "iv/base/Error.h"
#include "iv/ports/Executor.h"
#include "iv/ports/FileSystem.h"

namespace iv::logcat {

// Checks the blocks of a run that are stale for its layers. They are read
// again one after another, and only the layers they are stale for are
// evaluated, and only on lines that passed the layer below. A block with no
// such line is not read.
class Recheck {
 public:
  // i_context, i_blocks, i_panels, i_files, i_paths and i_workers must outlive
  // this object. i_bufferCount is how many blocks are read or evaluated at
  // once.
  Recheck(RunContext& i_context, BlockList& i_blocks, PanelSet& i_panels,
          ports::FileSystem& i_files,
          const std::vector<std::filesystem::path>& i_paths,
          std::shared_ptr<const CacheFolders> i_folders,
          ports::Executor& i_workers, const uint32_t i_bufferCount);
  Recheck(const Recheck&) = delete;
  Recheck& operator=(const Recheck&) = delete;

  // Starts the checking of stale blocks where it left off, as far as readers
  // and buffers allow. Blocks that need no reading are done at once.
  void next(const std::shared_ptr<Run>& i_owner);

  // A block was read: evaluates its stale layers.
  void read(RecheckRead i_result);

  // A block cannot be read.
  void readFailed(RecheckReadFailed i_result);

  // A block was evaluated.
  void done(BlockRechecked i_result);

  // Stops the rechecks and tells the panels that are not finished. False if
  // they had stopped already.
  bool fail(const base::Error& i_error);

  // The layers changed: the blocks are looked at again, from the first. A
  // failure ends with the layers that met it.
  void restart();

  // The block at the index, and those after it, are to be looked at again.
  void rewindTo(const size_t i_index);

  bool failed() const { return m_failed; }

 private:
  // Replaces the block at an index with a rechecked one.
  void setBlock(const size_t i_index,
                std::shared_ptr<const LayeredBlock> i_block);

  // Makes a block whose layers from the first stale one up have no line set,
  // because it cannot be read, and takes it in place of the old one.
  void setUnread(const size_t i_index, const LayeredBlock& i_block,
                 const LayerSet& i_layers);

  // Takes back the buffer of a task that is done.
  void giveBack(ReadBuffer i_buffer);

  std::unique_ptr<BlockRereader> makeReader() const;

  RunContext& m_context;
  BlockList& m_blocks;
  PanelSet& m_panels;
  ports::FileSystem& m_files;
  const std::vector<std::filesystem::path>& m_paths;
  std::shared_ptr<const CacheFolders> m_folders;
  ports::Executor& m_workers;
  uint32_t m_bufferCount;

  // One reader, which a read task has while it reads, and as many buffers as
  // there are blocks being read or evaluated at once.
  std::unique_ptr<BlockRereader> m_reader;  // none if there are no files
  std::vector<ReadBuffer> m_buffers;        // free ones, made as needed
  uint32_t m_count = 0U;                    // buffers lent to tasks
  size_t m_next = 0U;                       // the next block to look at
  bool m_failed = false;
  // The last file whose blocks could not be read again: the rest of it is
  // passed over, so that it is reported once.
  std::optional<uint32_t> m_failedFile;
};

}  // namespace iv::logcat
