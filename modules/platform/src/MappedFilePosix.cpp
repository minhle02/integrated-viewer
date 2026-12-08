#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <string>

#include "iv/base/PathText.h"
#include "iv/platform/MappedFile.h"

namespace iv::platform {
namespace {

// Not logged here: a missing file is routine for some callers (an optional
// font, say), a real problem for others. Whoever calls open() knows which,
// and logs accordingly.
std::unexpected<base::Error> failure(const base::ErrorCode i_code,
                                     const std::string& i_what,
                                     const std::filesystem::path& i_path) {
  return std::unexpected(
      base::Error{i_code, i_what + ": " + base::PathText::utf8(i_path)});
}

}  // namespace

std::expected<std::unique_ptr<MappedFile>, base::Error> MappedFile::open(
    const std::filesystem::path& i_path) {
  std::error_code status;
  if (!std::filesystem::is_regular_file(i_path, status)) {
    return failure(base::ERROR_CODE_NOT_FOUND, "not a file", i_path);
  }
  const uintmax_t size = std::filesystem::file_size(i_path, status);
  if (status) {
    return failure(base::ERROR_CODE_IO, "cannot open", i_path);
  }
  if (size == 0U) {
    return std::unique_ptr<MappedFile>(new MappedFile(nullptr, 0U));
  }

  const auto descriptor = ::open(i_path.c_str(), O_RDONLY | O_CLOEXEC);
  if (descriptor < 0) {
    return failure(base::ERROR_CODE_IO, "cannot open", i_path);
  }
  void* const data = ::mmap(nullptr, static_cast<size_t>(size), PROT_READ,
                            MAP_PRIVATE, descriptor, 0);
  ::close(descriptor);  // the mapping stays without it
  if (data == MAP_FAILED) {
    return failure(base::ERROR_CODE_IO, "cannot map", i_path);
  }
  return std::unique_ptr<MappedFile>(
      new MappedFile(data, static_cast<size_t>(size)));
}

MappedFile::~MappedFile() {
  if (m_data != nullptr) {
    ::munmap(m_data, m_size);
  }
}

std::span<const std::byte> MappedFile::bytes() const {
  return {static_cast<const std::byte*>(m_data), m_size};
}

}  // namespace iv::platform
