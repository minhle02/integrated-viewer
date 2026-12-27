#include "LoadPipeline.h"

#include <cassert>
#include <utility>

#include "CaptureReader.h"
#include "RunTasks.h"
#include "iv/base/Log.h"
#include "iv/base/PathText.h"

namespace iv::logcat {

LoadPipeline::LoadPipeline(RunContext& i_context, FileCaches& i_caches,
                           ports::FileSystem& i_files,
                           const std::vector<ports::FileRef>& i_refs,
                           ports::Executor& i_workers,
                           const EngineSettings& i_settings,
                           const std::optional<ports::FileExtent>& i_capture)
    : m_context(i_context),
      m_caches(i_caches),
      m_refs(i_refs),
      m_workers(i_workers),
      m_freeBuffers(i_settings.bufferCount) {
  assert(i_settings.bufferCount > 0U);
  if (i_capture) {
    assert(m_refs.size() == 1U);
    m_tail.emplace(*i_capture);
    // A capture that is cached is read in whole blocks, and its open tail.
    m_reader = std::make_unique<CaptureReader>(i_files, m_refs.front(),
                                               i_settings.blockSize,
                                               m_caches.at(0U).isBuilding());
  } else if (m_refs.empty()) {
    m_blockCount = 0U;  // there is nothing to load
  } else {
    auto plans =
        std::make_unique<PlanSource>(i_files, m_refs, i_settings.blockSize);
    m_plans = plans.get();
    m_reader = std::move(plans);
  }
}

void LoadPipeline::setPlan(const uint32_t i_file, FilePlan i_plan) {
  // Every check comes before the first read, so the reader is here.
  assert(m_plans != nullptr && m_reader);
  m_plans->setPlan(i_file, std::move(i_plan));
}

void LoadPipeline::follow(const uint32_t i_file,
                          std::vector<BlockRecord> i_records,
                          const bool i_sealed) {
  PlanUpdate& update = m_planUpdates[i_file];
  for (BlockRecord& record : i_records) {
    update.records.push_back(
        std::make_shared<const BlockRecord>(std::move(record)));
  }
  update.sealed = update.sealed || i_sealed;
  m_waiting = false;
}

void LoadPipeline::resume(const uint32_t i_file) {
  m_planUpdates[i_file].resume = true;
  m_waiting = false;
}

void LoadPipeline::grow(const ports::FileExtent& i_capture) {
  assert(m_tail);
  if (m_tail) {
    m_tail->grow(i_capture);
  }
}

bool LoadPipeline::readNext(const std::shared_ptr<Run>& i_owner) {
  if (!m_reader) {
    return false;  // a read is under way, or all is read
  }
  if (m_caches.nextUnchecked()) {
    return false;  // the plans are not all known yet
  }
  updatePlans();
  if (m_waiting) {
    return false;  // until a followed cache grows
  }
  if (m_tail) {
    const CaptureStep step = m_tail->step();
    if (step == CAPTURE_STEP_DONE) {
      m_reader.reset();
      m_blockCount = m_nextNumber;
      return true;
    }
    if (step == CAPTURE_STEP_WAIT) {
      return false;
    }
  }
  if (m_freeBuffers.empty()) {
    return false;
  }
  if (m_tail) {
    m_tail->extend(*m_reader);
  }
  ReadBuffer buffer = std::move(m_freeBuffers.back());
  m_freeBuffers.pop_back();
  m_workers.post(std::make_unique<ReadTask>(
      m_context.looper, i_owner, std::move(m_reader), std::move(buffer)));
  return false;
}

void LoadPipeline::unitRead(UnitRead i_result) {
  m_reader = std::move(i_result.reader);
  if (i_result.byteCount == 0U) {
    // The end of a file that gave no block of text, so none of it is being
    // written: its cache is sealed now, and it adds no block.
    m_freeBuffers.push_back(std::move(i_result.buffer));
    m_caches.seal(i_result.fileIndex, i_result.offset);
    return;
  }
  // The number is given now, so that a read without a block leaves no gap.
  const uint64_t number = m_nextNumber++;
  // A tail takes the place of the block it covers, and a whole block that comes
  // after one takes it too. The next place is of the one after a whole block.
  const uint64_t index = m_nextIndex;
  if (!i_result.tail) {
    ++m_nextIndex;
  }
  if (i_result.packed) {
    m_workers.post(std::make_unique<DecodeTask>(m_context.looper, number, index,
                                                std::move(i_result),
                                                m_context.layers));
    return;
  }
  // A capture's tail is not kept: what comes after it, which has its lines too,
  // will be.
  const bool encode =
      !i_result.tail && m_caches.at(i_result.fileIndex).isBuilding();
  m_workers.post(std::make_unique<BuildTask>(m_context.looper, number, index,
                                             std::move(i_result),
                                             m_context.layers, encode));
}

void LoadPipeline::readFailed(ReadFailed i_result) {
  m_reader = std::move(i_result.reader);
  m_freeBuffers.push_back(std::move(i_result.buffer));
  // A capture that failed gives nothing more, so no line is waited for.
  if (m_tail) {
    m_tail->failed();
  }
}

bool LoadPipeline::readDone(ReadDone i_result) {
  m_freeBuffers.push_back(std::move(i_result.buffer));
  if (i_result.reader->isWaiting()) {
    m_reader = std::move(i_result.reader);
    m_waiting = m_planUpdates.empty();
    return true;
  }
  if (m_tail) {
    m_reader = std::move(i_result.reader);
    m_tail->drained();
    return true;
  }
  m_blockCount = m_nextNumber;
  return false;
}

void LoadPipeline::parsed(BlockParsed i_result) {
  m_freeBuffers.push_back(std::move(i_result.buffer));
  m_early.emplace(i_result.number,
                  EarlyBlock{std::move(i_result.block), i_result.fileSize,
                             std::move(i_result.encoded), i_result.endsFile,
                             false, i_result.tail});
}

void LoadPipeline::written(BlockWritten i_result) {
  FileCache& cache = m_caches.at(i_result.fileIndex);
  EarlyBlock& early = m_early.at(i_result.number);
  early.writing = false;
  early.encoded.reset();
  if (i_result.record) {
    early.block.packed =
        std::make_shared<const BlockRecord>(std::move(*i_result.record));
    cache.written(std::move(i_result.writer), i_result.sealed);
  } else {
    // The block is added from its text, and so is the rest of the file.
    IV_LOG_WARNING("cannot write the cache of {}: {}",
                   base::PathText::utf8(m_refs.at(i_result.fileIndex).path),
                   i_result.record.error().message);
    cache.writeFailed();
  }
}

std::optional<EarlyBlock> LoadPipeline::takeReady(
    const std::shared_ptr<Run>& i_owner) {
  const auto found = m_early.find(m_commitNumber);
  if (found == m_early.end()) {
    return std::nullopt;
  }
  EarlyBlock& early = found->second;
  if (early.writing) {
    return std::nullopt;
  }
  const uint32_t file = early.block.position.fileIndex;
  if (early.encoded) {
    FileCache& cache = m_caches.at(file);
    if (cache.isIdle()) {
      const LayeredBlock& block = early.block;
      const std::optional<uint64_t> sealAt =
          early.endsFile
              ? std::optional(block.position.offset + block.byteCount)
              : std::nullopt;
      early.writing = true;
      m_workers.post(std::make_unique<WriteTask>(
          m_context.looper, i_owner, cache.startWrite(), m_commitNumber, file,
          std::move(*early.encoded), sealAt));
      return std::nullopt;
    }
    if (cache.isBuilding()) {
      return std::nullopt;  // the writer is busy with a block before
    }
    early.encoded.reset();  // the cache was given up
  } else if (!early.block.packed && !early.tail) {
    // A block of text that was not encoded: the cache, which must have no gap,
    // ends before it.
    m_caches.at(file).giveUp();
  }
  return std::move(m_early.extract(m_commitNumber++).mapped());
}

bool LoadPipeline::isLoading(const uint64_t i_addedSize) const {
  if (m_tail) {
    return m_tail->isCatchingUp(i_addedSize);
  }
  return !isComplete();
}

void LoadPipeline::releaseBuffers() {
  m_freeBuffers.clear();
  m_freeBuffers.shrink_to_fit();
}

void LoadPipeline::updatePlans() {
  if (m_plans == nullptr) {
    return;
  }
  for (auto& [file, update] : m_planUpdates) {
    m_plans->follow(file, std::move(update.records), update.sealed);
    if (update.resume) {
      m_plans->resume(file);
    }
  }
  m_planUpdates.clear();
}

}  // namespace iv::logcat
