#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <utility>

#include "MemoryByteSource.h"
#include "iv/ports/FileSystem.h"

namespace iv::logcat {

// A FileSystem of strings, for tests. Add the files before using it.
class MemoryFileSystem final : public ports::FileSystem {
 public:
  void add(const std::string& i_path, std::string i_content) {
    m_files[i_path].content = std::move(i_content);
  }

  // Reads of the file fail from i_offset on.
  void failFrom(const std::string& i_path, const uint64_t i_offset) {
    m_files.at(i_path).failOffset = i_offset;
  }

  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const std::filesystem::path& i_path) override {
    const auto found = m_files.find(i_path.string());
    if (found == m_files.end()) {
      return std::unexpected(
          base::Error{base::ERROR_CODE_NOT_FOUND, "no such file"});
    }
    auto source = std::make_unique<MemoryByteSource>(found->second.content);
    source->failFrom(found->second.failOffset);
    return source;
  }

 private:
  struct File {
    std::string content;
    uint64_t failOffset = std::numeric_limits<uint64_t>::max();
  };

  std::map<std::string, File> m_files;
};

}  // namespace iv::logcat
