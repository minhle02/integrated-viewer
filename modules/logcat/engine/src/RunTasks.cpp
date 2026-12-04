#include "RunTasks.h"

#include <cassert>
#include <optional>
#include <span>
#include <utility>

#include "iv/logcat/engine/BlockProcessor.h"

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
                     std::shared_ptr<const FilterSet> i_filters)
    : RunTask(std::move(i_looper), i_block.owner),
      m_number(i_number),
      m_block(std::move(i_block)),
      m_filters(std::move(i_filters)) {}

ports::TaskPriority ParseTask::priority() const {
  return ports::TASK_PRIORITY_LOW;
}

WorkerResult ParseTask::work() {
  ReadBuffer& buffer = m_block.buffer;
  if (!buffer.filters) {
    auto compiled = FilterEvaluator::create(*m_filters);
    if (!compiled) {
      return LoadFailed{owner(), std::move(compiled.error().error)};
    }
    buffer.filters.emplace(std::move(*compiled));
  }
  FilteredBlock block = BlockProcessor::filterBlock(
      BlockPosition{m_block.fileIndex, m_block.offset, 0U},
      std::span<const std::byte>(buffer.bytes).first(m_block.byteCount),
      *buffer.filters);
  return BlockParsed{owner(), m_number, std::move(m_block.buffer),
                     m_block.fileSize, std::move(block)};
}

}  // namespace iv::logcat
