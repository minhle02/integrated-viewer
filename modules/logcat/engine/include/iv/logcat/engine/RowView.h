#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "iv/logcat/engine/FilteredBlock.h"
#include "iv/logcat/engine/Request.h"
#include "iv/logcat/engine/RowMap.h"
#include "iv/logcat/engine/RowReader.h"

namespace iv::logcat {

// Whether rows may still be added to a view.
enum RowGrowth : uint8_t {
  ROW_GROWTH_OPEN = 0,
  ROW_GROWTH_DONE,
  ROW_GROWTH_MAX,
};

// One read of rows: the reader, lent until RowView::done gets it back, and
// which rows to read.
struct RowJob {
  std::unique_ptr<RowReader> reader;
  RowSelection selection;
};

// A list of rows and the fetches made of it. It reads nothing itself: it says
// what to read next, and whoever owns it has that done.
//
// Rows are read for one fetch at a time, so that answers come in the order
// asked.
class RowView {
 public:
  // i_reader reads the files whose blocks are added. There are i_fileCount of
  // them.
  RowView(const uint32_t i_fileCount, std::unique_ptr<RowReader> i_reader);

  // Blocks of one file must be added in file order.
  void add(std::shared_ptr<const FilteredBlock> i_block);

  uint64_t rowCount() const;

  // Every block added, by file and then in file order.
  std::vector<std::shared_ptr<const FilteredBlock>> blocks() const;

  // It replaces a fetch that is still waiting.
  void fetch(const FetchRows& i_request);

  // It replaces a copy that is still waiting, and is read before the fetch.
  void copy(const FetchCopy& i_request);

  // What to read now. Nothing if rows are being read, none are asked for, or
  // the line asked for may still be added.
  std::optional<RowJob> next(const RowGrowth i_growth);

  // Takes back the reader of a job.
  void done(std::unique_ptr<RowReader> i_reader);

 private:
  // The rows of a copy. It never waits: rows not there are left out.
  RowSelection select(const FetchCopy& i_request) const;

  // The rows that answer i_request, or nothing if it has to wait for them.
  std::optional<RowSelection> select(const FetchRows& i_request,
                                     const RowGrowth i_growth) const;

  RowMap m_rows;
  // Null while a job has it.
  std::unique_ptr<RowReader> m_reader;
  std::optional<FetchRows> m_fetch;  // not yet part of a job
  std::optional<FetchCopy> m_copy;   // not yet part of a job
};

}  // namespace iv::logcat
