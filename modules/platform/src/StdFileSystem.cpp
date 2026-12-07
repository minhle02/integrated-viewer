#include "iv/platform/StdFileSystem.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <ios>
#include <system_error>
#include <utility>

namespace iv::platform {
namespace {

class StdByteSource final : public ports::ByteSource {
 public:
  StdByteSource(std::ifstream i_stream, const uint64_t i_size)
      : m_stream(std::move(i_stream)), m_size(i_size) {}

  uint64_t size() const override { return m_size; }

  std::expected<size_t, base::Error> read(
      const uint64_t i_offset, const std::span<std::byte> o_buffer) override {
    if (i_offset >= m_size || o_buffer.empty()) {
      return 0U;
    }
    const size_t wanted = static_cast<size_t>(
        std::min<uint64_t>(o_buffer.size(), m_size - i_offset));

    m_stream.clear();
    m_stream.seekg(static_cast<std::streamoff>(i_offset));
    m_stream.read(reinterpret_cast<char*>(o_buffer.data()),
                  static_cast<std::streamsize>(wanted));
    if (m_stream.bad() || m_stream.gcount() == 0) {
      return std::unexpected(
          base::Error{base::ERROR_CODE_IO, "failed to read file"});
    }
    return static_cast<size_t>(m_stream.gcount());
  }

 private:
  std::ifstream m_stream;
  uint64_t m_size;
};

}  // namespace

std::expected<std::unique_ptr<ports::ByteSource>, base::Error>
StdFileSystem::open(const std::filesystem::path& i_path) {
  std::error_code status;
  if (!std::filesystem::is_regular_file(i_path, status)) {
    return std::unexpected(base::Error{base::ERROR_CODE_NOT_FOUND,
                                       "not a file: " + i_path.string()});
  }
  const uintmax_t size = std::filesystem::file_size(i_path, status);
  std::ifstream stream(i_path, std::ios::binary);
  if (status || !stream) {
    return std::unexpected(
        base::Error{base::ERROR_CODE_IO, "cannot open: " + i_path.string()});
  }
  return std::make_unique<StdByteSource>(std::move(stream),
                                         static_cast<uint64_t>(size));
}

std::expected<ports::FileInfo, base::Error> StdFileSystem::info(
    const std::filesystem::path& i_path) {
  std::error_code status;
  const uintmax_t size = std::filesystem::file_size(i_path, status);
  if (status) {
    return std::unexpected(base::Error{base::ERROR_CODE_NOT_FOUND,
                                       "not a file: " + i_path.string()});
  }
  const auto written = std::filesystem::last_write_time(i_path, status);
  if (status) {
    return std::unexpected(base::Error{
        base::ERROR_CODE_IO, "cannot read the time of " + i_path.string()});
  }
  return ports::FileInfo{static_cast<uint64_t>(size),
                         std::chrono::duration_cast<std::chrono::milliseconds>(
                             written.time_since_epoch())
                             .count()};
}

}  // namespace iv::platform
