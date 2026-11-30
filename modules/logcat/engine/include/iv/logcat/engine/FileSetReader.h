#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/engine/BlockReader.h"
#include "iv/ports/ByteSource.h"
#include "iv/ports/FileSystem.h"

namespace iv::logcat {

// A block, and the file it is from.
struct FileBlock {
  uint32_t fileIndex = 0U;  // position of the file in the list, from 0
  uint64_t fileSize = 0U;
  Block block;
};

// Why a file could not be read.
struct FileError {
  uint32_t fileIndex = 0U;
  base::Error error;
};

// Reads a list of files one after another, in blocks that end on line
// boundaries. A block never holds parts of two files.
class FileSetReader {
 public:
  // i_files must outlive the reader. i_blockSize must not be 0.
  FileSetReader(ports::FileSystem& i_files,
                std::vector<std::filesystem::path> i_paths,
                const size_t i_blockSize);
  FileSetReader(const FileSetReader&) = delete;
  FileSetReader& operator=(const FileSetReader&) = delete;

  /**
   * @brief Reads the next block, opening each file when it is reached.
   *
   * @param[out] o_buffer Holds the block afterwards, as with BlockReader.
   *
   * @return The block, or `std::nullopt` after the last file. Files without
   *         any bytes are passed over. An error means one file cannot be
   *         opened or read: the next call goes on with the file after it.
   */
  std::expected<std::optional<FileBlock>, FileError> next(
      std::vector<std::byte>& o_buffer);

 private:
  // Leaves the current file for the next one.
  void closeFile();

  ports::FileSystem& m_files;
  std::vector<std::filesystem::path> m_paths;
  size_t m_blockSize;
  size_t m_index = 0U;  // the current file
  std::unique_ptr<ports::ByteSource> m_source;
  std::optional<BlockReader> m_reader;  // reads m_source, while a file is open
};

}  // namespace iv::logcat
