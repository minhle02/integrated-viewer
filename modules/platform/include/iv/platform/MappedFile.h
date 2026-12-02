#pragma once

#include <cstddef>
#include <expected>
#include <filesystem>
#include <memory>
#include <span>

#include "iv/base/Error.h"

namespace iv::platform {

// A file's bytes, read from the disk by the system as they are used. They are
// not copied, so they add little to the program's own memory.
//
// The file must not be changed while it is mapped: a shortened one crashes the
// program that reads past its new end. So it suits files that are installed,
// such as fonts, and not logs.
//
// There is no Windows implementation yet.
class MappedFile {
 public:
  static std::expected<std::unique_ptr<MappedFile>, base::Error> open(
      const std::filesystem::path& i_path);

  ~MappedFile();

  MappedFile(const MappedFile&) = delete;
  MappedFile& operator=(const MappedFile&) = delete;
  MappedFile(MappedFile&&) = delete;
  MappedFile& operator=(MappedFile&&) = delete;

  // Valid for as long as this object is.
  std::span<const std::byte> bytes() const;

 private:
  MappedFile(void* const i_data, const size_t i_size)
      : m_data(i_data), m_size(i_size) {}

  // Null for an empty file, which cannot be mapped.
  void* m_data;
  size_t m_size;
};

}  // namespace iv::platform
