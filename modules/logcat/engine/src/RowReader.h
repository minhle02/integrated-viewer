#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "RowMap.h"
#include "UnitSource.h"
#include "cache/BlockCodec.h"
#include "cache/CacheFolders.h"
#include "iv/logcat/api/Row.h"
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

// Reads rows from the files of a load, or from their caches. It keeps the
// last two blocks it decoded, as a scroll asks for the same ones again. One
// thread at a time may use it.
class RowReader {
 public:
  // i_paths are those the rows were loaded from. i_files must outlive the
  // reader.
  RowReader(ports::FileSystem& i_files,
            std::vector<std::filesystem::path> i_paths,
            std::shared_ptr<const CacheFolders> i_caches = nullptr);

  // Reads the rows at i_locations, which must be in row order. Their line
  // numbers across all files are not set. Does not throw for a file that
  // cannot be read: the error is in the result.
  RowBatch read(const std::span<const RowLocation> i_locations);

 private:
  // A block of the cache, decoded.
  struct Decoded {
    std::shared_ptr<const BlockRecord> record;
    uint32_t fileIndex = 0U;
    DecodedBlock block;
  };

  // The block of the cache, decoded whole.
  std::expected<const DecodedBlock*, base::Error> decoded(
      const FilteredBlock& i_block);

  ports::FileSystem& m_files;
  std::vector<std::filesystem::path> m_paths;
  std::shared_ptr<const CacheFolders> m_caches;
  BlockCodec m_codec;
  std::vector<Decoded> m_decoded;  // the newest last
  std::vector<std::byte> m_frames;
};

}  // namespace iv::logcat
