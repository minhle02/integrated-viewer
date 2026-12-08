#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "FilteredBlock.h"
#include "iv/logcat/api/LineId.h"

namespace iv::logcat {

struct RowLocation {
  std::shared_ptr<const FilteredBlock> block;
  uint64_t line = 0U;  // line number within the block
};

// Maps row numbers of the view to lines, and back. Rows are the visible lines
// of all files, ordered by file and then by line. Files may be filled in any
// order. Copying it copies the list, not the blocks.
class RowMap {
 public:
  explicit RowMap(const uint32_t i_fileCount);

  // Blocks of one file must be added in file order.
  void add(std::shared_ptr<const FilteredBlock> i_block);

  // Replaces the last block added by one of the same file that starts at the
  // same line and has at least its lines, with the same of them visible: the
  // open tail of a capture that grew. Rows before it do not move.
  void replaceLast(std::shared_ptr<const FilteredBlock> i_block);

  // Takes away the last block added of a file, and its rows. For a panel that
  // took the open tail of a capture, and cannot take it as it is now.
  void removeLast(const uint32_t i_fileIndex);

  uint64_t rowCount() const;

  // The line shown on a row, counting from 0.
  std::optional<RowLocation> find(const uint64_t i_row) const;

  // The number of rows before a line. For a visible line that is its row, and
  // for a hidden one the row of the next visible line. Empty if the line has
  // not been added.
  std::optional<uint64_t> rowOf(const LineId i_id) const;

 private:
  struct Entry {
    std::shared_ptr<const FilteredBlock> block;
    uint64_t rowsBefore = 0U;  // rows of earlier blocks of the same file
    uint64_t rowCount = 0U;
  };

  static uint64_t fileRowCount(const std::vector<Entry>& i_entries);

  std::vector<std::vector<Entry>> m_files;
  uint64_t m_rowCount = 0U;
};

}  // namespace iv::logcat
