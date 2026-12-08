#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdint>
#include <string>
#include <system_error>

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

// A handle that closes with its owner. Null and invalid both mean none.
class Handle {
 public:
  explicit Handle(const HANDLE i_value) : m_value(i_value) {}
  Handle(const Handle&) = delete;
  Handle& operator=(const Handle&) = delete;
  Handle(Handle&&) = delete;
  Handle& operator=(Handle&&) = delete;
  ~Handle() {
    if (valid()) {
      ::CloseHandle(m_value);
    }
  }

  HANDLE value() const { return m_value; }
  bool valid() const {
    return m_value != nullptr && m_value != INVALID_HANDLE_VALUE;
  }

 private:
  HANDLE m_value;
};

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

  const Handle file(::CreateFileW(i_path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                  nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                                  nullptr));
  if (!file.valid()) {
    return failure(base::ERROR_CODE_IO, "cannot open", i_path);
  }
  const Handle mapping(::CreateFileMappingW(file.value(), nullptr,
                                            PAGE_READONLY, 0U, 0U, nullptr));
  if (!mapping.valid()) {
    return failure(base::ERROR_CODE_IO, "cannot map", i_path);
  }
  void* const data =
      ::MapViewOfFile(mapping.value(), FILE_MAP_READ, 0U, 0U, 0U);
  if (data == nullptr) {
    return failure(base::ERROR_CODE_IO, "cannot map", i_path);
  }
  return std::unique_ptr<MappedFile>(
      new MappedFile(data, static_cast<size_t>(size)));
}

MappedFile::~MappedFile() {
  if (m_data != nullptr) {
    ::UnmapViewOfFile(m_data);
  }
}

std::span<const std::byte> MappedFile::bytes() const {
  return {static_cast<const std::byte*>(m_data), m_size};
}

}  // namespace iv::platform
