#include "RunTasks.h"

#include <cassert>
#include <optional>
#include <span>
#include <utility>

#include "BlockProcessor.h"

namespace iv::logcat {

ReadTask::ReadTask(std::shared_ptr<Looper> i_looper, std::shared_ptr<Run> i_run,
                   std::unique_ptr<BlockSource> i_reader, ReadBuffer i_buffer)
    : RunTask(std::move(i_looper), std::move(i_run)),
      m_reader(std::move(i_reader)),
      m_buffer(std::move(i_buffer)) {}

ports::TaskPriority ReadTask::priority() const {
  return ports::TASK_PRIORITY_NORMAL;
}

WorkerResult ReadTask::work() {
  auto result = m_reader->next(m_buffer.bytes);
  if (!result) {
    return ReadFailed{owner(), std::move(m_reader), std::move(m_buffer),
                      std::move(result.error())};
  }
  const std::optional<FileBlock>& next = *result;
  if (!next) {
    return ReadDone{owner(), std::move(m_reader), std::move(m_buffer)};
  }
  assert(next->block.bytes.data() == m_buffer.bytes.data());
  return BlockLoaded{owner(),
                     std::move(m_reader),
                     std::move(m_buffer),
                     next->block.bytes.size(),
                     next->fileIndex,
                     next->fileSize,
                     next->block.offset};
}

ParseTask::ParseTask(std::shared_ptr<Looper> i_looper, const uint64_t i_number,
                     BlockLoaded i_block,
                     std::shared_ptr<const LayerSet> i_layers)
    : RunTask(std::move(i_looper), i_block.owner),
      m_number(i_number),
      m_block(std::move(i_block)),
      m_layers(std::move(i_layers)) {}

ports::TaskPriority ParseTask::priority() const {
  return ports::TASK_PRIORITY_LOW;
}

WorkerResult ParseTask::work() {
  ReadBuffer& buffer = m_block.buffer;
  LayerRules rules = BlockProcessor::rulesOf(*m_layers, m_number);
  const auto compiled =
      BlockProcessor::compile(*m_layers, LAYER_FILTERS, buffer, rules);
  if (!compiled) {
    return LoadFailed{owner(), compiled.error().error};
  }
  const std::span<const std::byte> bytes =
      std::span<const std::byte>(buffer.bytes).first(m_block.byteCount);
  const LayeredBlock indexed = BlockProcessor::index(
      BlockPosition{m_block.fileIndex, m_block.offset, 0U}, bytes);
  LayeredBlock block = BlockProcessor::evaluate(indexed, bytes, LAYER_FILTERS,
                                                rules, m_layers->versions);
  return BlockParsed{owner(), m_number, std::move(m_block.buffer),
                     m_block.fileSize, std::move(block)};
}

RecheckReadTask::RecheckReadTask(std::shared_ptr<Looper> i_looper,
                                 std::shared_ptr<Run> i_run,
                                 std::unique_ptr<BlockRereader> i_reader,
                                 ReadBuffer i_buffer, const size_t i_index,
                                 std::shared_ptr<const LayeredBlock> i_block,
                                 std::shared_ptr<const LayerSet> i_layers)
    : RecheckBase(std::move(i_looper), std::move(i_run)),
      m_reader(std::move(i_reader)),
      m_buffer(std::move(i_buffer)),
      m_index(i_index),
      m_block(std::move(i_block)),
      m_layers(std::move(i_layers)) {}

ports::TaskPriority RecheckReadTask::priority() const {
  return ports::TASK_PRIORITY_NORMAL;
}

WorkerResult RecheckReadTask::work() {
  auto read = m_reader->read(*m_block, m_buffer.bytes);
  if (!read) {
    return RecheckReadFailed{owner(),
                             std::move(m_reader),
                             std::move(m_buffer),
                             m_index,
                             std::move(m_block),
                             std::move(m_layers),
                             std::move(read.error())};
  }
  return RecheckRead{owner(), std::move(m_reader), std::move(m_buffer),
                     m_index, std::move(m_block),  std::move(m_layers)};
}

RecheckTask::RecheckTask(std::shared_ptr<Looper> i_looper, RecheckRead i_read)
    : RecheckBase(std::move(i_looper), i_read.owner),
      m_read(std::move(i_read)) {}

ports::TaskPriority RecheckTask::priority() const {
  return ports::TASK_PRIORITY_LOW;
}

WorkerResult RecheckTask::work() {
  const LayerSet& layers = *m_read.layers;
  const LayeredBlock& block = *m_read.block;
  const Layer from = LayeredBlocks::firstStale(block, layers);
  LayerRules rules = BlockProcessor::rulesOf(layers, m_read.index);
  const auto compiled =
      BlockProcessor::compile(layers, from, m_read.buffer, rules);
  if (!compiled) {
    return RecheckFailed{owner(), compiled.error().error};
  }
  LayeredBlock rechecked = BlockProcessor::evaluate(
      block, m_read.buffer.bytes, from, rules, layers.versions);
  return BlockRechecked{owner(), std::move(m_read.buffer), m_read.index,
                        std::move(m_read.layers), std::move(rechecked)};
}

}  // namespace iv::logcat
