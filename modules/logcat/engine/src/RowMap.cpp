#include "RowMap.h"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <iterator>
#include <utility>

#include "iv/base/Log.h"
#include "iv/logcat/core/LineBits.h"

namespace iv::logcat {

RowMap::RowMap(const uint32_t i_fileCount) : m_files(i_fileCount) {}

void RowMap::add(std::shared_ptr<const FilteredBlock> i_block) {
  assert(i_block && i_block->position.fileIndex < m_files.size());
  std::vector<Entry>& entries = m_files[i_block->position.fileIndex];
  assert(entries.empty() || i_block->position.firstLine ==
                                entries.back().block->position.firstLine +
                                    entries.back().block->lines->lineCount());

  const uint64_t rowsBefore = fileRowCount(entries);
  const uint64_t rowCount = LineBits::count(*i_block->visible);
  entries.push_back(Entry{std::move(i_block), rowsBefore, rowCount});
  m_rowCount += rowCount;
}

void RowMap::replaceLast(std::shared_ptr<const FilteredBlock> i_block) {
  assert(i_block && i_block->position.fileIndex < m_files.size());
  std::vector<Entry>& entries = m_files[i_block->position.fileIndex];
  assert(!entries.empty() && entries.back().block->position.firstLine ==
                                 i_block->position.firstLine);
  Entry& last = entries.back();
  const uint64_t rowCount = LineBits::count(*i_block->visible);
  if (rowCount < last.rowCount) {
    // A tail only gains lines, so it should only gain rows. Said before the
    // check below stops a debug build.
    IV_LOG_ERROR(
        "the tail of file {} at byte {} was replaced by one with fewer rows: "
        "{} rows of {} lines before, {} rows of {} lines now, {} bytes before "
        "and {} now",
        i_block->position.fileIndex, i_block->position.offset, last.rowCount,
        last.block->lines->lineCount(), rowCount, i_block->lines->lineCount(),
        last.block->byteCount, i_block->byteCount);
  }
  assert(rowCount >= last.rowCount);
  m_rowCount += rowCount - last.rowCount;
  last.rowCount = rowCount;
  last.block = std::move(i_block);
}

void RowMap::removeLast(const uint32_t i_fileIndex) {
  assert(i_fileIndex < m_files.size() && !m_files[i_fileIndex].empty());
  std::vector<Entry>& entries = m_files[i_fileIndex];
  m_rowCount -= entries.back().rowCount;
  entries.pop_back();
}

uint64_t RowMap::rowCount() const { return m_rowCount; }

std::optional<RowLocation> RowMap::find(const uint64_t i_row) const {
  uint64_t row = i_row;
  for (const std::vector<Entry>& entries : m_files) {
    const uint64_t inFile = fileRowCount(entries);
    if (row >= inFile) {
      row -= inFile;
      continue;
    }
    // The last block starting at or before the row. Blocks without rows share
    // their start with the block after them, so they are passed over.
    const auto after =
        std::ranges::upper_bound(entries, row, {}, &Entry::rowsBefore);
    const Entry& entry = *std::prev(after);
    const auto line =
        LineBits::findNth(*entry.block->visible, row - entry.rowsBefore);
    if (!line) {
      return std::nullopt;
    }
    return RowLocation{entry.block, *line};
  }
  return std::nullopt;
}

std::optional<uint64_t> RowMap::rowOf(const LineId i_id) const {
  if (i_id.segment >= m_files.size()) {
    return std::nullopt;
  }
  const std::vector<Entry>& entries = m_files[i_id.segment];
  const auto after = std::ranges::upper_bound(
      entries, i_id.line, {},
      [](const Entry& i_entry) { return i_entry.block->position.firstLine; });
  if (after == entries.begin()) {
    return std::nullopt;
  }
  const Entry& entry = *std::prev(after);
  const uint64_t lineInBlock = i_id.line - entry.block->position.firstLine;
  if (lineInBlock >= entry.block->lines->lineCount()) {
    return std::nullopt;
  }

  uint64_t rows = entry.rowsBefore +
                  LineBits::countBefore(*entry.block->visible, lineInBlock);
  for (size_t file = 0U; file < i_id.segment; ++file) {
    rows += fileRowCount(m_files[file]);
  }
  return rows;
}

uint64_t RowMap::fileRowCount(const std::vector<Entry>& i_entries) {
  return i_entries.empty()
             ? 0U
             : i_entries.back().rowsBefore + i_entries.back().rowCount;
}

}  // namespace iv::logcat
