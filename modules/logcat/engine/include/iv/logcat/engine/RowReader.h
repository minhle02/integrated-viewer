#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "iv/logcat/core/FilterEvaluator.h"
#include "iv/logcat/engine/FileSetReader.h"
#include "iv/logcat/engine/Row.h"
#include "iv/logcat/engine/RowMap.h"
#include "iv/ports/FileSystem.h"

namespace iv::logcat {

// The rows chosen to answer a fetch, and where they are.
struct RowSelection {
  uint64_t firstRow = 0U;              // row number of the first location
  uint64_t rowCount = 0U;              // all rows there are
  std::optional<uint64_t> anchorRow;   // row of the line asked for, if one was
  std::vector<RowLocation> locations;  // one per row, in row order
  uint64_t ticket = 0U;                // that of the fetch answered
  bool forCopy = false;                // the fetch was a FetchCopy
};

// The rows read. After an error, they are those before it.
struct RowBatch {
  std::vector<Row> rows;
  std::optional<FileError> error;
};

// Reads rows from the files of a load, and finds which filters match them. One
// thread at a time may use it.
class RowReader {
 public:
  // i_paths and i_filterSet are those the rows were loaded with. i_files must
  // outlive the reader.
  RowReader(ports::FileSystem& i_files,
            std::vector<std::filesystem::path> i_paths,
            std::shared_ptr<const FilterSet> i_filterSet);

  // Reads the rows at i_locations, which must be in row order. Their line
  // numbers across all files are not set. Does not throw for a file that
  // cannot be read: the error is in the result.
  RowBatch read(const std::span<const RowLocation> i_locations);

 private:
  ports::FileSystem& m_files;
  std::vector<std::filesystem::path> m_paths;
  std::shared_ptr<const FilterSet> m_filterSet;
  std::optional<FilterEvaluator> m_filters;  // compiled by the first read
};

}  // namespace iv::logcat
