#include "RunTasks.h"

#include <cassert>
#include <exception>
#include <optional>
#include <span>
#include <utility>

#include "iv/logcat/engine/BlockProcessor.h"

namespace iv::logcat {

RunTask::RunTask(std::shared_ptr<Looper> i_looper, std::shared_ptr<Run> i_run)
    : m_looper(std::move(i_looper)), m_run(std::move(i_run)) {}

void RunTask::run() noexcept {
  try {
    try {
      m_looper->post(work());
    } catch (const std::exception& error) {
      m_looper->post(WorkerResult(
          LoadFailed{m_run, {base::ERROR_CODE_UNKNOWN, error.what()}}));
    }
  } catch (...) {
    std::terminate();  // the failure itself cannot be reported
  }
}

ReadTask::ReadTask(std::shared_ptr<Looper> i_looper, std::shared_ptr<Run> i_run,
                   std::unique_ptr<FileSetReader> i_reader, ReadBuffer i_buffer)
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
    return ReadDone{owner()};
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
    : RunTask(std::move(i_looper), i_block.run),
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

RowTask::RowTask(std::shared_ptr<Looper> i_looper, std::shared_ptr<Run> i_run,
                 std::unique_ptr<RowReader> i_reader, RowSelection i_selection)
    : RunTask(std::move(i_looper), std::move(i_run)),
      m_reader(std::move(i_reader)),
      m_selection(std::move(i_selection)) {}

ports::TaskPriority RowTask::priority() const {
  return ports::TASK_PRIORITY_HIGH;
}

WorkerResult RowTask::work() {
  RowBatch batch = m_reader->read(m_selection.locations);
  return RowsRead{owner(), std::move(m_reader), std::move(m_selection),
                  std::move(batch)};
}

}  // namespace iv::logcat
