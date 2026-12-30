#pragma once

// The tasks of a run, other than RowTask.

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>

#include "BlockRereader.h"
#include "BlockScanner.h"
#include "EngineTask.h"
#include "LayerSet.h"
#include "LayeredBlock.h"
#include "ReadBuffer.h"
#include "UnitSource.h"
#include "WorkerResult.h"
#include "cache/BlockCodec.h"
#include "cache/CacheWriter.h"
#include "iv/ports/CacheStore.h"
#include "iv/ports/FileSystem.h"

namespace iv::logcat {

using RunTask = EngineTask<Run, LoadFailed>;
using RecheckBase = EngineTask<Run, RecheckFailed>;

// Checks the cache of one file.
class CheckTask final : public RunTask {
 public:
  // i_files and i_caches must outlive the task.
  CheckTask(std::shared_ptr<Looper> i_looper, std::shared_ptr<Run> i_run,
            ports::FileSystem& i_files, ports::CacheStore& i_caches,
            ports::FileRef i_file, const uint32_t i_fileIndex);

  ports::TaskPriority priority() const override;

 private:
  WorkerResult work() override;

  ports::FileSystem& m_files;
  ports::CacheStore& m_caches;
  ports::FileRef m_ref;
  uint32_t m_fileIndex;
};

// Reads the next unit.
class ReadTask final : public RunTask {
 public:
  ReadTask(std::shared_ptr<Looper> i_looper, std::shared_ptr<Run> i_run,
           std::unique_ptr<UnitSource> i_reader, ReadBuffer i_buffer);

  ports::TaskPriority priority() const override;

 private:
  WorkerResult work() override;

  std::unique_ptr<UnitSource> m_reader;
  ReadBuffer m_buffer;
};

// Indexes one block of text and evaluates every layer on it, and encodes it
// for the cache if asked to.
class BuildTask final : public RunTask {
 public:
  // i_unit is the result of the read. Its reader has been taken out.
  // i_number is the number of the read, from 0, which says in what order the
  // blocks are added. i_index is the block's place in the load, from 0, which
  // is what the limits of the layers count: a capture's tail is read again as
  // it grows, each time with a number of its own and always with the same
  // index. The filters of i_layers are compiled into the block's buffer if it
  // has not got them yet.
  BuildTask(std::shared_ptr<Looper> i_looper, const uint64_t i_number,
            const uint64_t i_index, UnitRead i_unit,
            std::shared_ptr<const LayerSet> i_layers, const bool i_encode);

  ports::TaskPriority priority() const override;

 private:
  WorkerResult work() override;

  uint64_t m_number;
  uint64_t m_index;
  UnitRead m_unit;
  std::shared_ptr<const LayerSet> m_layers;
  bool m_encode;
};

// Decodes one block of the cache and evaluates every layer on it.
class DecodeTask final : public RunTask {
 public:
  // The number and the index are as for BuildTask.
  DecodeTask(std::shared_ptr<Looper> i_looper, const uint64_t i_number,
             const uint64_t i_index, UnitRead i_unit,
             std::shared_ptr<const LayerSet> i_layers);

  ports::TaskPriority priority() const override;

 private:
  WorkerResult work() override;

  uint64_t m_number;
  uint64_t m_index;
  UnitRead m_unit;
  std::shared_ptr<const LayerSet> m_layers;
};

// Writes one block to its file's cache, and seals the cache after it if asked.
class WriteTask final : public RunTask {
 public:
  WriteTask(std::shared_ptr<Looper> i_looper, std::shared_ptr<Run> i_run,
            std::unique_ptr<CacheWriter> i_writer, const uint64_t i_number,
            const uint32_t i_fileIndex, EncodedBlock i_block,
            const std::optional<uint64_t> i_sealAt);

  ports::TaskPriority priority() const override;

 private:
  WorkerResult work() override;

  std::unique_ptr<CacheWriter> m_writer;
  uint64_t m_number;
  uint32_t m_fileIndex;
  EncodedBlock m_block;
  std::optional<uint64_t> m_sealAt;  // the size of the source, to seal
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

// Reads one block for a scan, and scans it. A scan has one of these at a time,
// so the read and the work are one task.
class ScanTask final : public EngineTask<Run, ScanFailed> {
 public:
  // i_scanner was told what to scan for.
  ScanTask(std::shared_ptr<Looper> i_looper, std::shared_ptr<Run> i_run,
           std::unique_ptr<BlockScanner> i_scanner,
           std::shared_ptr<const LayeredBlock> i_block, const size_t i_maxRows);

  ports::TaskPriority priority() const override;

 private:
  WorkerResult work() override;

  std::unique_ptr<BlockScanner> m_scanner;
  std::shared_ptr<const LayeredBlock> m_block;
  size_t m_maxRows;
};

}  // namespace iv::logcat
