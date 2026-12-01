#include "iv/logcat/engine/Run.h"

#include <algorithm>
#include <cassert>
#include <utility>
#include <variant>

#include "RunTasks.h"

namespace iv::logcat {

Run::Run(const uint64_t i_number, std::vector<std::filesystem::path> i_paths,
         std::shared_ptr<const FilterSet> i_filters, const Ports i_ports,
         std::shared_ptr<Looper> i_looper, EventSink& i_events,
         const SessionSettings& i_settings)
    : m_number(i_number),
      m_looper(std::move(i_looper)),
      m_events(&i_events),
      m_loadWorkers(&i_ports.executor),
      m_rowWorkers(&i_ports.executor),
      m_freeBuffers(i_settings.bufferCount),
      m_filters(std::move(i_filters)),
      m_fileCount(static_cast<uint32_t>(i_paths.size())),
      m_rows(m_fileCount),
      m_fileStarts(m_fileCount),
      m_rowReader(
          std::make_unique<RowReader>(i_ports.files, i_paths, m_filters)) {
  assert(i_settings.bufferCount > 0U);
  if (i_paths.empty()) {
    m_blockCount = 0U;  // there is nothing to load
  } else {
    m_reader = std::make_unique<FileSetReader>(
        i_ports.files, std::move(i_paths), i_settings.blockSize);
  }
}

void Run::start() {
  m_events->publish(RowCountChanged{m_number, 0U});
  readNext();
}

void Run::detach() {
  m_events = &m_nullEvents;
  m_loadWorkers = &m_nullWorkers;
  m_rowWorkers = &m_nullWorkers;
}

void Run::fail(base::Error i_error) {
  m_loadWorkers = &m_nullWorkers;
  m_events->publish(EngineError{m_number, std::nullopt, std::move(i_error)});
  fetchNext();  // a fetch may be waiting for a line that will not come
}

void Run::fetch(const FetchRows& i_request) {
  m_fetch = i_request;
  fetchNext();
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
  m_rowReader = std::move(i_result.reader);
  const RowSelection& selection = i_result.selection;
  RowBatch& batch = i_result.batch;
  for (Row& row : batch.rows) {
    row.lineNumber = m_fileStarts[row.id.segment] + row.id.line;
  }
  if (batch.error) {
    m_events->publish(EngineError{m_number, batch.error->fileIndex,
                                  std::move(batch.error->error)});
  }
  m_events->publish(RowsReady{m_number, selection.firstRow, selection.rowCount,
                              selection.anchorRow, std::move(batch.rows)});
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
  m_fileLines += block.lines.lineCount();
  m_lineCount += block.lines.lineCount();

  const LoadProgress progress{
      m_number,         m_fileIndex,
      m_fileCount,      block.position.offset + block.byteCount,
      i_early.fileSize, m_lineCount};
  m_rows.add(std::make_shared<const FilteredBlock>(std::move(block)));
  m_events->publish(RowCountChanged{m_number, m_rows.rowCount()});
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
  if (!m_rowReader || !m_fetch) {
    return;  // rows are being read, or none are asked for
  }
  std::optional<RowSelection> selection = select(*m_fetch);
  if (!selection) {
    return;
  }
  m_fetch.reset();
  m_rowWorkers->post(std::make_unique<RowTask>(m_looper, shared_from_this(),
                                               std::move(m_rowReader),
                                               std::move(*selection)));
}

std::optional<RowSelection> Run::select(const FetchRows& i_request) const {
  RowSelection selection;
  selection.rowCount = m_rows.rowCount();
  uint64_t first = 0U;
  if (const auto* const line = std::get_if<LineId>(&i_request.start)) {
    // A hidden line has the row of the next visible one.
    const std::optional<uint64_t> row = m_rows.rowOf(*line);
    if (row && *row < selection.rowCount) {
      selection.anchorRow = row;
      first = *row;
    } else if (isLoading()) {
      return std::nullopt;  // no visible line there yet
    } else {
      first = selection.rowCount;
    }
  } else {
    first = std::get<uint64_t>(i_request.start);
  }

  const uint64_t count =
      std::min<uint64_t>(i_request.count, selection.rowCount);
  if (first >= selection.rowCount) {
    first = selection.rowCount - count;  // the last page
  }
  selection.firstRow = first;
  const uint64_t end = std::min(first + count, selection.rowCount);
  selection.locations.reserve(static_cast<size_t>(end - first));
  for (uint64_t row = first; row < end; ++row) {
    if (auto location = m_rows.find(row)) {
      selection.locations.push_back(std::move(*location));
    }
  }
  return selection;
}

}  // namespace iv::logcat
