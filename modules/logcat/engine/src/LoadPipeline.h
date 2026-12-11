#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <vector>

#include "CaptureExtent.h"
#include "CaptureTail.h"
#include "LayeredBlock.h"
#include "ReadBuffer.h"
#include "RunContext.h"
#include "UnitSource.h"
#include "WorkerResult.h"
#include "cache/BlockCodec.h"
#include "cache/BlockRecord.h"
#include "cache/FileCaches.h"
#include "cache/PlanSource.h"
#include "iv/logcat/engine/EngineSettings.h"
#include "iv/ports/Executor.h"
#include "iv/ports/FileSystem.h"

namespace iv::logcat {

// A parsed block waiting for those before it, and to be written.
struct EarlyBlock {
  LayeredBlock block;
  uint64_t fileSize = 0U;
  std::optional<EncodedBlock> encoded;  // until it is written
  bool endsFile = false;
  bool writing = false;  // a WriteTask has it
  bool tail = false;     // the open tail of a capture
};

// The reading of one load: of a list of files, or of a capture.
//
// Units are read one at a time and numbered: blocks of text, or blocks of a
// cache. Several are parsed or decoded at once, with every layer evaluated, and
// they are given out in number order. A block of text whose file has a cache
// being written is written to it first, one write at a time in number order, so
// no row is shown past the newest block of the cache.
class LoadPipeline {
 public:
  // i_context, i_caches, i_files, i_paths and i_workers must outlive this
  // object. With i_capture, i_paths is the one file of that capture.
  LoadPipeline(RunContext& i_context, FileCaches& i_caches,
               ports::FileSystem& i_files,
               const std::vector<std::filesystem::path>& i_paths,
               ports::Executor& i_workers, const EngineSettings& i_settings,
               const std::optional<CaptureExtent>& i_capture);
  LoadPipeline(const LoadPipeline&) = delete;
  LoadPipeline& operator=(const LoadPipeline&) = delete;

  // Whether it reads a list of files, whose plans their caches decide.
  bool readsFiles() const { return m_plans != nullptr; }

  bool isCapture() const { return m_tail.has_value(); }

  // How a file is read, before it is reached.
  void setPlan(const uint32_t i_file, FilePlan i_plan);

  // What came of a cache that another engine writes: more records of it, or
  // its writer sealed it.
  void follow(const uint32_t i_file, std::vector<BlockRecord> i_records,
              const bool i_sealed);

  // Its writer is gone, and this engine goes on with the file.
  void resume(const uint32_t i_file);

  // The capture goes further now, or has ended.
  void grow(const CaptureExtent& i_capture);

  // Reads the next block, if the reader is here, the plans are known, a buffer
  // is free and there is more to read. True if this found that there is nothing
  // more to read, ever.
  bool readNext(const std::shared_ptr<Run>& i_owner);

  // A unit was read: posts its parsing or decoding.
  void unitRead(UnitRead i_result);

  // A read failed. The next one goes on with what can still be read.
  void readFailed(ReadFailed i_result);

  // The reader had nothing to give. False if it never will again.
  bool readDone(ReadDone i_result);

  void parsed(BlockParsed i_result);
  void written(BlockWritten i_result);

  // The block that comes next in number order, if it can be added. If it is to
  // be written first, its write is posted instead.
  std::optional<EarlyBlock> takeReady(const std::shared_ptr<Run>& i_owner);

  // Whether everything is read and taken.
  bool isComplete() const { return m_blockCount == m_commitNumber; }

  // Whether the load may still add blocks that a fetch of a line should wait
  // for, with i_addedSize bytes of the last file in blocks. For a capture, that
  // is until it has caught up with what there was when it began: what comes
  // later may be long in coming.
  bool isLoading(const uint64_t i_addedSize) const;

  // Frees what it read with.
  void releaseBuffers();

 private:
  // What a followed cache brought, for the reader when it is back.
  struct PlanUpdate {
    std::vector<std::shared_ptr<const BlockRecord>> records;
    bool sealed = false;
    bool resume = false;
  };

  // Gives the reader what came of the caches it follows.
  void updatePlans();

  RunContext& m_context;
  FileCaches& m_caches;
  const std::vector<std::filesystem::path>& m_paths;
  ports::Executor& m_workers;

  // Null while a read task has it, and once everything is read.
  std::unique_ptr<UnitSource> m_reader;
  // The reader, as a reader of plans, if it is one. Used only while it is
  // here.
  PlanSource* m_plans = nullptr;
  bool m_waiting = false;  // it waits for a followed cache to grow
  std::map<uint32_t, PlanUpdate> m_planUpdates;
  std::optional<CaptureTail> m_tail;  // if the load is of a capture
  std::vector<ReadBuffer> m_freeBuffers;

  uint64_t m_nextNumber = 0U;  // number of the next block to be read
  // The place in the load of the next block to be read, which the limits of the
  // layers count. It is the number, but for a capture's tail: that is read
  // again as it grows, each time with a number of its own, and keeps one place.
  uint64_t m_nextIndex = 0U;
  uint64_t m_commitNumber = 0U;          // number of the next block to be taken
  std::optional<uint64_t> m_blockCount;  // set once everything is read
  std::map<uint64_t, EarlyBlock> m_early;
};

}  // namespace iv::logcat
