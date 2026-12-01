#include "SearchTasks.h"

#include <span>
#include <utility>

#include "iv/logcat/core/TextMatcher.h"
#include "iv/logcat/engine/BlockProcessor.h"

namespace iv::logcat {

SearchReadTask::SearchReadTask(std::shared_ptr<Looper> i_looper,
                               std::shared_ptr<Search> i_search,
                               std::unique_ptr<SearchReader> i_reader,
                               SearchBuffer i_buffer, const size_t i_number,
                               std::shared_ptr<const FilteredBlock> i_block)
    : SearchTask(std::move(i_looper), std::move(i_search)),
      m_reader(std::move(i_reader)),
      m_buffer(std::move(i_buffer)),
      m_number(i_number),
      m_block(std::move(i_block)) {}

ports::TaskPriority SearchReadTask::priority() const {
  return ports::TASK_PRIORITY_NORMAL;
}

WorkerResult SearchReadTask::work() {
  auto read = m_reader->read(*m_block, m_buffer.bytes);
  if (!read) {
    return SearchReadFailed{owner(), std::move(m_reader), std::move(m_buffer),
                            m_number, std::move(read.error())};
  }
  return SearchBlockRead{owner(), std::move(m_reader), std::move(m_buffer),
                         m_number};
}

MatchTask::MatchTask(std::shared_ptr<Looper> i_looper, SearchBlockRead i_read,
                     std::shared_ptr<const FilteredBlock> i_block,
                     std::shared_ptr<const TextMatch> i_pattern)
    : SearchTask(std::move(i_looper), i_read.owner),
      m_read(std::move(i_read)),
      m_block(std::move(i_block)),
      m_pattern(std::move(i_pattern)) {}

ports::TaskPriority MatchTask::priority() const {
  return ports::TASK_PRIORITY_LOW;
}

WorkerResult MatchTask::work() {
  SearchBuffer& buffer = m_read.buffer;
  if (!buffer.matcher) {
    auto compiled = TextMatcher::create(std::span(m_pattern.get(), 1U));
    if (!compiled) {
      return SearchFailed{owner(), std::move(compiled.error().error)};
    }
    buffer.matcher.emplace(std::move(*compiled));
  }
  FilteredBlock found =
      BlockProcessor::searchBlock(*m_block, buffer.bytes, *buffer.matcher);
  return BlockSearched{owner(), std::move(m_read.buffer), m_read.block,
                       std::move(found)};
}

}  // namespace iv::logcat
