#include "Recheck.h"

#include <algorithm>
#include <span>
#include <utility>

#include "BlockProcessor.h"
#include "RunTasks.h"

namespace iv::logcat {

Recheck::Recheck(RunContext& i_context, BlockList& i_blocks, PanelSet& i_panels,
                 ports::FileSystem& i_files,
                 const std::vector<ports::FileRef>& i_refs,
                 std::shared_ptr<const CacheFolders> i_folders,
                 ports::Executor& i_workers, const uint32_t i_bufferCount)
    : m_context(i_context),
      m_blocks(i_blocks),
      m_panels(i_panels),
      m_files(i_files),
      m_refs(i_refs),
      m_folders(std::move(i_folders)),
      m_workers(i_workers),
      m_bufferCount(i_bufferCount),
      m_reader(makeReader()) {}

void Recheck::next(const std::shared_ptr<Run>& i_owner) {
  if (m_failed) {
    return;
  }
  const LayerSet& layers = *m_context.layers;
  while (m_next < m_blocks.size()) {
    const std::shared_ptr<const LayeredBlock> block = m_blocks.at(m_next);
    const Layer from = LayeredBlocks::firstStale(*block, layers);
    if (from == LAYER_MAX) {
      ++m_next;
      continue;
    }
    // A layer that no line of a block of the cache may pass, by its summary,
    // needs no read of the block. Nor does a time layer that its times
    // decide.
    const BlockTimes times = LayeredBlocks::timesOf(*block);
    const LayerRules rules = BlockProcessor::rulesOf(
        layers, m_next, LayeredBlocks::summaryOf(*block), &times);
    if (block->position.fileIndex == m_failedFile) {
      setUnread(m_next, *block, layers);
    } else if (!BlockProcessor::needsBytes(*block, from, rules)) {
      // What the layers let through is known without reading the block.
      setBlock(m_next,
               std::make_shared<const LayeredBlock>(BlockProcessor::evaluate(
                   *block, std::span<const std::byte>{}, from, rules,
                   layers.versions)));
    } else if (m_reader && m_count < m_bufferCount) {
      ReadBuffer buffer;
      if (!m_buffers.empty()) {
        buffer = std::move(m_buffers.back());
        m_buffers.pop_back();
      }
      ++m_count;
      m_workers.post(std::make_unique<RecheckReadTask>(
          m_context.looper, i_owner, std::move(m_reader), std::move(buffer),
          m_next, block, m_context.layers));
    } else {
      return;  // the reader or a buffer is busy: come back when it is free
    }
    ++m_next;
  }
  if (m_count == 0U) {
    // Nothing is being read again, so what it read with is not needed.
    m_buffers.clear();
    m_buffers.shrink_to_fit();
  }
}

void Recheck::read(RecheckRead i_result) {
  m_reader = std::move(i_result.reader);
  m_workers.post(
      std::make_unique<RecheckTask>(m_context.looper, std::move(i_result)));
}

void Recheck::readFailed(RecheckReadFailed i_result) {
  m_reader = std::move(i_result.reader);
  giveBack(std::move(i_result.buffer));
  // Unless newer layers came meanwhile, whose scan will look at it again, or
  // the block was a capture's tail that has been replaced.
  if (LayerSets::lowestChanged(*i_result.layers, *m_context.layers) !=
          LAYER_MAX ||
      !m_blocks.isCurrent(i_result.index, *i_result.block)) {
    return;
  }
  const LayeredBlock& block = *i_result.block;
  const Layer from = LayeredBlocks::firstStale(block, *m_context.layers);
  const uint32_t file = block.position.fileIndex;
  setUnread(i_result.index, block, *m_context.layers);
  // The rest of the file is passed over, so it is reported once.
  if (m_failedFile != file) {
    m_failedFile = file;
    m_panels.publishError(from, file, i_result.error);
  }
}

void Recheck::done(BlockRechecked i_result) {
  giveBack(std::move(i_result.buffer));
  // A result of layers that have been replaced is dropped. The scan that came
  // with the newer ones looks at the block again. So is one of a capture's
  // tail that has been replaced since, which is looked at again too.
  if (LayerSets::lowestChanged(*i_result.layers, *m_context.layers) ==
          LAYER_MAX &&
      m_blocks.isCurrent(i_result.index, i_result.block)) {
    setBlock(i_result.index,
             std::make_shared<const LayeredBlock>(std::move(i_result.block)));
  }
}

bool Recheck::fail(const base::Error& i_error) {
  if (m_failed) {
    return false;
  }
  m_failed = true;
  m_panels.publishUnfinished(i_error);
  return true;
}

void Recheck::restart() {
  m_next = 0U;
  m_failedFile.reset();
  if (m_failed) {
    m_failed = false;
    m_count = 0U;
    m_buffers.clear();
    // A failed task did not bring its reader back.
    m_reader = makeReader();
  }
}

void Recheck::rewindTo(const size_t i_index) {
  m_next = std::min(m_next, i_index);
}

void Recheck::setBlock(const size_t i_index,
                       std::shared_ptr<const LayeredBlock> i_block) {
  m_panels.blockRechecked(m_blocks.replace(i_index, std::move(i_block)));
}

void Recheck::setUnread(const size_t i_index, const LayeredBlock& i_block,
                        const LayerSet& i_layers) {
  const Layer from = LayeredBlocks::firstStale(i_block, i_layers);
  LayerRules rules = BlockProcessor::rulesOf(i_layers, i_index, nullptr);
  for (uint8_t layer = from; layer < LAYER_MAX; ++layer) {
    rules[layer].covers = false;
  }
  setBlock(i_index,
           std::make_shared<const LayeredBlock>(
               BlockProcessor::evaluate(i_block, std::span<const std::byte>{},
                                        from, rules, i_layers.versions)));
}

void Recheck::giveBack(ReadBuffer i_buffer) {
  if (m_count > 0U) {
    --m_count;
  }
  m_buffers.push_back(std::move(i_buffer));
}

std::unique_ptr<BlockRereader> Recheck::makeReader() const {
  if (m_refs.empty()) {
    return nullptr;
  }
  return std::make_unique<BlockRereader>(m_files, m_refs, m_folders);
}

}  // namespace iv::logcat
