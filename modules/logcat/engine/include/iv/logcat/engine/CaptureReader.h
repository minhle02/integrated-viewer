#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

#include "iv/logcat/engine/BlockReader.h"
#include "iv/logcat/engine/BlockSource.h"
#include "iv/ports/ByteSource.h"
#include "iv/ports/FileSystem.h"

namespace iv::logcat {

// Reads a capture from its start in blocks, as far as it has been told the
// file goes. Each time it is told of more, it goes on where it stopped.
class CaptureReader final : public BlockSource {
 public:
  // i_files must outlive the reader. i_blockSize must not be 0. Nothing is
  // opened until there is something to read.
  CaptureReader(ports::FileSystem& i_files, std::filesystem::path i_path,
                const size_t i_blockSize);
  CaptureReader(const CaptureReader&) = delete;
  CaptureReader& operator=(const CaptureReader&) = delete;
  ~CaptureReader() override;

  // Nothing means that all up to the size given has been read. After an error
  // it gives nothing more.
  std::expected<std::optional<FileBlock>, FileError> next(
      std::vector<std::byte>& o_buffer) override;

  void extendTo(const uint64_t i_size) override;

 private:
  // The file as far as it may be read, opened again when it has grown.
  class GrowingSource;

  std::unique_ptr<GrowingSource> m_source;
  BlockReader m_reader;  // reads m_source, so it comes after it
  bool m_failed = false;
};

}  // namespace iv::logcat
