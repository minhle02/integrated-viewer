#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

#include "BlockReader.h"
#include "UnitSource.h"
#include "iv/ports/ByteSource.h"
#include "iv/ports/FileSystem.h"

namespace iv::logcat {

// Reads a capture from its start in blocks, as far as it has been told the
// file goes. Each time it is told of more, it goes on where it stopped.
//
// For a capture that is cached, it gives instead whole blocks, which end at
// the block size or a change of date, and the open tail after them: all
// there is after the last whole block. The tail is given again, longer, each
// time the capture grows, until it becomes a whole block. Once the capture
// has ended, every block is whole.
class CaptureReader final : public UnitSource {
 public:
  // i_files must outlive the reader. i_blockSize must not be 0. Nothing is
  // opened until there is something to read. With i_tails, it gives whole
  // blocks and tails, as for a cached capture.
  CaptureReader(ports::FileSystem& i_files, std::filesystem::path i_path,
                const size_t i_blockSize, const bool i_tails = false);
  CaptureReader(const CaptureReader&) = delete;
  CaptureReader& operator=(const CaptureReader&) = delete;
  ~CaptureReader() override;

  // Nothing means that all up to the size given has been read. After an error
  // it gives nothing more.
  std::expected<std::optional<Unit>, FileError> next(
      std::vector<std::byte>& o_buffer) override;

  void extendTo(const uint64_t i_size) override;
  void end() override;

 private:
  // The file as far as it may be read, opened again when it has grown.
  class GrowingSource;

  // Reads a whole block, or the tail.
  std::expected<std::optional<Unit>, FileError> nextOfTails(
      std::vector<std::byte>& o_buffer);

  std::unique_ptr<GrowingSource> m_source;
  BlockReader m_reader;  // reads m_source, so it comes after it
  size_t m_blockSize;
  bool m_tails;
  bool m_ended = false;
  uint64_t m_tailStart = 0U;     // where the open tail starts
  uint64_t m_givenTailEnd = 0U;  // where the tail last given ended, if any
  bool m_failed = false;
};

}  // namespace iv::logcat
