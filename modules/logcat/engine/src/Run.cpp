#include "iv/logcat/engine/Run.h"

#include <cassert>
#include <utility>

#include "LoadTasks.h"

namespace iv::logcat {

Run::Run(const uint64_t i_number, std::vector<std::filesystem::path> i_paths,
         const Ports i_ports, std::shared_ptr<Looper> i_looper,
         EventSink& i_events, const SessionSettings& i_settings)
    : m_number(i_number),
      m_looper(std::move(i_looper)),
      m_events(&i_events),
      m_workers(&i_ports.executor),
      m_freeBuffers(i_settings.bufferCount),
      m_fileCount(static_cast<uint32_t>(i_paths.size())),
      m_rows(m_fileCount) {
  assert(i_settings.bufferCount > 0U);
  if (!i_paths.empty()) {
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
  m_workers = &m_nullWorkers;
}

void Run::fail(base::Error i_error) {
  m_workers = &m_nullWorkers;
  m_events->publish(EngineError{m_number, std::nullopt, std::move(i_error)});
}

void Run::on(BlockLoaded i_result) {
  m_reader = std::move(i_result.reader);
  // The number is given now, so that a read without a block leaves no gap.
  m_workers->post(std::make_unique<ParseTask>(m_looper, m_nextNumber++,
                                              std::move(i_result)));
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
}

void Run::on(const LoadFailed& i_result) { fail(i_result.error); }

void Run::readNext() {
  if (!m_reader || m_freeBuffers.empty()) {
    return;  // a read is under way or all is read, or no buffer is free
  }
  std::vector<std::byte> buffer = std::move(m_freeBuffers.back());
  m_freeBuffers.pop_back();
  m_workers->post(std::make_unique<ReadTask>(
      m_looper, shared_from_this(), std::move(m_reader), std::move(buffer)));
}

void Run::commit(EarlyBlock i_early) {
  FilteredBlock& block = i_early.block;
  // Files are added in order, so a new index means the next file.
  if (block.position.fileIndex != m_fileIndex) {
    m_fileIndex = block.position.fileIndex;
    m_fileLines = 0U;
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

}  // namespace iv::logcat
