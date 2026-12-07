#include "CaptureReader.h"

#include <algorithm>
#include <utility>

namespace iv::logcat {

class CaptureReader::GrowingSource final : public ports::ByteSource {
 public:
  GrowingSource(ports::FileSystem& i_files, std::filesystem::path i_path)
      : m_files(i_files), m_path(std::move(i_path)) {}

  uint64_t size() const override { return m_size; }

  std::expected<size_t, base::Error> read(
      const uint64_t i_offset, const std::span<std::byte> o_buffer) override {
    if (i_offset >= m_size || o_buffer.empty()) {
      return 0U;
    }
    const size_t wanted = static_cast<size_t>(
        std::min<uint64_t>(o_buffer.size(), m_size - i_offset));
    // An open file may not see what was added after it was opened.
    if (!m_file || i_offset + wanted > m_file->size()) {
      auto opened = m_files.open(m_path);
      if (!opened) {
        return std::unexpected(std::move(opened.error()));
      }
      m_file = std::move(*opened);
    }
    auto count = m_file->read(i_offset, o_buffer.first(wanted));
    // Nothing here would look like the end of what there is.
    if (count && *count == 0U) {
      return std::unexpected(base::Error{base::ERROR_CODE_IO,
                                         "the capture is shorter than it was"});
    }
    return count;
  }

  void extendTo(const uint64_t i_size) { m_size = i_size; }

 private:
  ports::FileSystem& m_files;
  std::filesystem::path m_path;
  std::unique_ptr<ports::ByteSource> m_file;
  uint64_t m_size = 0U;  // as far as it may be read
};

CaptureReader::CaptureReader(ports::FileSystem& i_files,
                             std::filesystem::path i_path,
                             const size_t i_blockSize)
    : m_source(std::make_unique<GrowingSource>(i_files, std::move(i_path))),
      m_reader(*m_source, i_blockSize) {}

CaptureReader::~CaptureReader() = default;

std::expected<std::optional<Unit>, FileError> CaptureReader::next(
    std::vector<std::byte>& o_buffer) {
  if (m_failed) {
    return std::nullopt;
  }
  auto block = m_reader.next(o_buffer);
  if (!block) {
    m_failed = true;
    return std::unexpected(FileError{0U, std::move(block.error())});
  }
  if (!*block) {
    return std::nullopt;
  }
  return Unit{.fileIndex = 0U,
              .fileSize = m_source->size(),
              .offset = (*block)->offset,
              .bytes = (*block)->bytes,
              .packed = nullptr,
              .endsFile = false};
}

void CaptureReader::extendTo(const uint64_t i_size) {
  m_source->extendTo(i_size);
}

}  // namespace iv::logcat
