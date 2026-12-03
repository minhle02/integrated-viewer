#include "iv/logcat/engine/Run.h"

#include <cassert>
#include <utility>

#include "RunTasks.h"

namespace iv::logcat {

Run::Run(const uint64_t i_number, std::vector<std::filesystem::path> i_paths,
         std::shared_ptr<const FilterSet> i_filters, const Ports i_ports,
         std::shared_ptr<Looper> i_looper, EventSink& i_events,
         const SessionSettings& i_settings)
    : m_number(i_number),
      m_ports(i_ports),
      m_looper(std::move(i_looper)),
      m_events(&i_events),
      m_loadWorkers(&i_ports.executor),
      m_rowWorkers(&i_ports.executor),
      m_freeBuffers(i_settings.bufferCount),
      m_bufferCount(i_settings.bufferCount),
      m_paths(std::move(i_paths)),
      m_filters(std::move(i_filters)),
      m_fileCount(static_cast<uint32_t>(m_paths.size())),
      m_view(m_fileCount,
             std::make_unique<RowReader>(i_ports.files, m_paths, m_filters)),
      m_fileStarts(m_fileCount) {
  assert(i_settings.bufferCount > 0U);
  if (m_paths.empty()) {
    m_blockCount = 0U;  // there is nothing to load
  } else {
    m_reader = std::make_unique<FileSetReader>(i_ports.files, m_paths,
                                               i_settings.blockSize);
  }
  m_search = std::make_shared<Search>(
      SearchPlan{m_number, m_searchNumber, nullptr, {}, m_filters, {}, {}},
      m_ports, m_looper, *m_events, m_bufferCount);
}

void Run::start() {
  m_events->publish(RowCountChanged{m_number, 0U});
  readNext();
}

void Run::detach() {
  m_events = &m_nullEvents;
  m_loadWorkers = &m_nullWorkers;
  m_rowWorkers = &m_nullWorkers;
  m_search->detach();
}

void Run::fail(base::Error i_error) {
  m_loadWorkers = &m_nullWorkers;
  m_events->publish(EngineError{m_number, std::nullopt, std::move(i_error)});
  fetchNext();  // a fetch may be waiting for a line that will not come
}

void Run::copy(const FetchCopy& i_request) {
  if (i_request.from == COPY_SOURCE_RESULTS) {
    m_search->copy(i_request);
    return;
  }
  m_view.copy(i_request);
  fetchNext();
}

void Run::fetch(const FetchRows& i_request) {
  m_view.fetch(i_request);
  fetchNext();
}

void Run::search(const TextMatch& i_pattern) {
  replaceSearch(SearchPlan{m_number, ++m_searchNumber,
                           std::make_shared<const TextMatch>(i_pattern),
                           m_paths, m_filters, m_view.blocks(), m_fileStarts});
  m_search->start();
}

void Run::clearSearch() {
  replaceSearch(
      SearchPlan{m_number, ++m_searchNumber, nullptr, {}, m_filters, {}, {}});
  // So that the app can drop what it still gets of the earlier one.
  m_events->publish(SearchProgress{m_number, m_searchNumber, 0U, 0U, 0U});
}

void Run::fetchResults(const FetchRows& i_request) {
  m_search->fetch(i_request);
}

void Run::on(BlockLoaded i_result) {
  m_reader = std::move(i_result.reader);
  // The number is given now, so that a read without a block leaves no gap.
  m_loadWorkers->post(std::make_unique<ParseTask>(
      m_looper, m_nextNumber++, std::move(i_result), m_filters));
  readNext();
}

void Run::on(ReadFailed i_result) {
  m_reader = std::move(i_result.reader);
  m_freeBuffers.push_back(std::move(i_result.buffer));
  m_events->publish(EngineError{m_number, i_result.error.fileIndex,
                                std::move(i_result.error.error)});
  readNext();
}

void Run::on(const ReadDone& /*i_result*/) {
  m_blockCount = m_nextNumber;
  finishIfComplete();
  fetchNext();
}

void Run::on(BlockParsed i_result) {
  m_freeBuffers.push_back(std::move(i_result.buffer));
  m_early.emplace(i_result.number,
                  EarlyBlock{std::move(i_result.block), i_result.fileSize});
  while (m_early.contains(m_commitNumber)) {
    commit(std::move(m_early.extract(m_commitNumber).mapped()));
    ++m_commitNumber;
  }
  finishIfComplete();
  readNext();
  fetchNext();
}

void Run::on(RowsRead i_result) {
  m_view.done(std::move(i_result.reader));
  const RowSelection& selection = i_result.selection;
  RowBatch& batch = i_result.batch;
  for (Row& row : batch.rows) {
    row.lineNumber = m_fileStarts[row.id.segment] + row.id.line;
  }
  if (batch.error) {
    m_events->publish(EngineError{m_number, batch.error->fileIndex,
                                  std::move(batch.error->error)});
  }
  if (selection.forCopy) {
    m_events->publish(
        CopyReady{m_number, selection.ticket, std::move(batch.rows)});
  } else {
    m_events->publish(RowsReady{m_number, selection.firstRow,
                                selection.rowCount, selection.anchorRow,
                                std::move(batch.rows), selection.ticket});
  }
  fetchNext();
}

void Run::on(const LoadFailed& i_result) { fail(i_result.error); }

void Run::readNext() {
  if (!m_reader || m_freeBuffers.empty()) {
    return;  // a read is under way or all is read, or no buffer is free
  }
  ReadBuffer buffer = std::move(m_freeBuffers.back());
  m_freeBuffers.pop_back();
  m_loadWorkers->post(std::make_unique<ReadTask>(
      m_looper, shared_from_this(), std::move(m_reader), std::move(buffer)));
}

void Run::commit(EarlyBlock i_early) {
  FilteredBlock& block = i_early.block;
  // Files are added in order, so a new index means the next file.
  if (block.position.fileIndex != m_fileIndex) {
    m_fileIndex = block.position.fileIndex;
    m_fileLines = 0U;
    m_fileStarts[m_fileIndex] = m_lineCount;
  }
  block.position.firstLine = m_fileLines;
  m_fileLines += block.lines->lineCount();
  m_lineCount += block.lines->lineCount();

  const LoadProgress progress{
      m_number,         m_fileIndex,
      m_fileCount,      block.position.offset + block.byteCount,
      i_early.fileSize, m_lineCount};
  m_view.add(std::make_shared<const FilteredBlock>(std::move(block)));
  m_events->publish(RowCountChanged{m_number, m_view.rowCount()});
  m_events->publish(progress);
}

void Run::finishIfComplete() {
  if (m_blockCount != m_commitNumber) {
    return;
  }
  // A finished load needs its rows, not the memory it read them with.
  m_freeBuffers.clear();
  m_freeBuffers.shrink_to_fit();
  m_events->publish(LoadFinished{m_number});
}

bool Run::isLoading() const {
  return m_loadWorkers != &m_nullWorkers && m_blockCount != m_commitNumber;
}

void Run::fetchNext() {
  std::optional<RowJob> job =
      m_view.next(isLoading() ? ROW_GROWTH_OPEN : ROW_GROWTH_DONE);
  if (job) {
    m_rowWorkers->post(std::make_unique<RowTask<Run, LoadFailed>>(
        m_looper, shared_from_this(), std::move(job->reader),
        std::move(job->selection)));
  }
}

void Run::replaceSearch(SearchPlan i_plan) {
  auto next = std::make_shared<Search>(std::move(i_plan), m_ports, m_looper,
                                       *m_events, m_bufferCount);
  m_search->detach();
  m_search = std::move(next);
}

}  // namespace iv::logcat
