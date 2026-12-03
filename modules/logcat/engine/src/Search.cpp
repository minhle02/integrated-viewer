#include "iv/logcat/engine/Search.h"

#include <cassert>
#include <utility>

#include "SearchTasks.h"
#include "iv/logcat/core/LineBits.h"
#include "iv/logcat/engine/BlockProcessor.h"

namespace iv::logcat {

Search::Search(SearchPlan i_plan, const Ports i_ports,
               std::shared_ptr<Looper> i_looper, EventSink& i_events,
               const uint32_t i_bufferCount)
    : m_plan(std::move(i_plan)),
      m_looper(std::move(i_looper)),
      m_events(&i_events),
      m_searchWorkers(&i_ports.executor),
      m_rowWorkers(&i_ports.executor),
      m_view(static_cast<uint32_t>(m_plan.paths.size()),
             std::make_unique<RowReader>(i_ports.files, m_plan.paths,
                                         m_plan.filters)) {
  assert(i_bufferCount > 0U);
  for (const auto& block : m_plan.blocks) {
    m_rowsCovered += LineBits::count(block->visibleBits);
  }
  if (!m_plan.blocks.empty()) {
    m_reader = std::make_unique<SearchReader>(i_ports.files, m_plan.paths);
    m_freeBuffers.resize(i_bufferCount);
  }
}

void Search::start() {
  m_events->publish(
      SearchProgress{m_plan.run, m_plan.search, m_rowsCovered, 0U, 0U});
  if (m_plan.blocks.empty()) {
    m_events->publish(SearchFinished{m_plan.run, m_plan.search});
    return;
  }
  advance();
}

void Search::detach() {
  m_events = &m_nullEvents;
  m_searchWorkers = &m_nullWorkers;
  m_rowWorkers = &m_nullWorkers;
}

void Search::fail(base::Error i_error) {
  m_searchWorkers = &m_nullWorkers;
  m_events->publish(
      SearchError{m_plan.run, m_plan.search, std::nullopt, std::move(i_error)});
  fetchNext();  // a fetch may be waiting for a line that will not come
}

void Search::copy(const FetchCopy& i_request) {
  m_view.copy(i_request);
  fetchNext();
}

void Search::fetch(const FetchRows& i_request) {
  m_view.fetch(i_request);
  fetchNext();
}

void Search::on(SearchBlockRead i_result) {
  m_reader = std::move(i_result.reader);
  std::shared_ptr<const FilteredBlock> block = m_plan.blocks[i_result.block];
  m_searchWorkers->post(std::make_unique<MatchTask>(
      m_looper, std::move(i_result), std::move(block), m_plan.pattern));
  advance();
}

void Search::on(SearchReadFailed i_result) {
  m_reader = std::move(i_result.reader);
  m_freeBuffers.push_back(std::move(i_result.buffer));
  // The rest of the file is passed over, so it is reported once.
  const FilteredBlock& block = *m_plan.blocks[i_result.block];
  m_failedFile = block.position.fileIndex;
  m_events->publish(SearchError{m_plan.run, m_plan.search, m_failedFile,
                                std::move(i_result.error)});
  m_early.emplace(i_result.block, BlockProcessor::withoutRows(block));
  advance();
}

void Search::on(BlockSearched i_result) {
  m_freeBuffers.push_back(std::move(i_result.buffer));
  m_early.emplace(i_result.block, std::move(i_result.found));
  advance();
}

void Search::on(ResultsRead i_result) {
  m_view.done(std::move(i_result.reader));
  const RowSelection& selection = i_result.selection;
  RowBatch& batch = i_result.batch;
  for (Row& row : batch.rows) {
    row.lineNumber = m_plan.fileStarts[row.id.segment] + row.id.line;
  }
  if (batch.error) {
    m_events->publish(SearchError{m_plan.run, m_plan.search,
                                  batch.error->fileIndex,
                                  std::move(batch.error->error)});
  }
  if (selection.forCopy) {
    m_events->publish(
        CopyReady{m_plan.run, selection.ticket, std::move(batch.rows)});
  } else {
    m_events->publish(ResultsReady{
        m_plan.run, m_plan.search, selection.firstRow, selection.rowCount,
        selection.anchorRow, std::move(batch.rows), selection.ticket});
  }
  fetchNext();
}

void Search::on(const SearchFailed& i_result) { fail(i_result.error); }

void Search::advance() {
  const size_t blockCount = m_plan.blocks.size();
  while (m_nextBlock < blockCount && isSkipped(*m_plan.blocks[m_nextBlock])) {
    m_early.emplace(m_nextBlock,
                    BlockProcessor::withoutRows(*m_plan.blocks[m_nextBlock]));
    ++m_nextBlock;
  }
  while (m_early.contains(m_commitBlock)) {
    commit(std::move(m_early.extract(m_commitBlock).mapped()));
  }
  if (m_reader && !m_freeBuffers.empty() && m_nextBlock < blockCount) {
    SearchBuffer buffer = std::move(m_freeBuffers.back());
    m_freeBuffers.pop_back();
    m_searchWorkers->post(std::make_unique<SearchReadTask>(
        m_looper, shared_from_this(), std::move(m_reader), std::move(buffer),
        m_nextBlock, m_plan.blocks[m_nextBlock]));
    ++m_nextBlock;
  }
  fetchNext();
}

bool Search::isSkipped(const FilteredBlock& i_block) const {
  return LineBits::count(i_block.visibleBits) == 0U ||
         m_failedFile == i_block.position.fileIndex;
}

void Search::commit(FilteredBlock i_found) {
  m_rowsSearched += LineBits::count(m_plan.blocks[m_commitBlock]->visibleBits);
  m_view.add(std::make_shared<const FilteredBlock>(std::move(i_found)));
  ++m_commitBlock;
  m_events->publish(SearchProgress{m_plan.run, m_plan.search, m_rowsCovered,
                                   m_rowsSearched, m_view.rowCount()});
  if (m_commitBlock == m_plan.blocks.size()) {
    // A finished search needs its results, not what it searched with.
    m_reader.reset();
    m_freeBuffers.clear();
    m_freeBuffers.shrink_to_fit();
    m_events->publish(SearchFinished{m_plan.run, m_plan.search});
  }
}

bool Search::isSearching() const {
  return m_searchWorkers != &m_nullWorkers &&
         m_commitBlock < m_plan.blocks.size();
}

void Search::fetchNext() {
  std::optional<RowJob> job =
      m_view.next(isSearching() ? ROW_GROWTH_OPEN : ROW_GROWTH_DONE);
  if (job) {
    m_rowWorkers->post(std::make_unique<RowTask<Search, SearchFailed>>(
        m_looper, shared_from_this(), std::move(job->reader),
        std::move(job->selection)));
  }
}

}  // namespace iv::logcat
