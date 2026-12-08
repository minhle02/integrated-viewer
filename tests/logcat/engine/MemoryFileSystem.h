#pragma once

#include <atomic>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <utility>

#include "MemoryByteSource.h"
#include "iv/base/Hash.h"
#include "iv/ports/FileSystem.h"

namespace iv::logcat {

// A FileSystem of strings, for tests. Add the files before using it.
class MemoryFileSystem final : public ports::FileSystem {
 public:
  void add(const std::string& i_path, std::string i_content) {
    m_files[i_path].content = std::move(i_content);
  }

  // How many reads of the file there have been since the last reset, from any
  // thread.
  uint64_t readCount(const std::string& i_path) const {
    return m_files.at(i_path).reads;
  }

  void resetReadCounts() {
    for (auto& [path, file] : m_files) {
      file.reads = 0U;
    }
  }

  // The time its identity holds.
  void setModified(const std::string& i_path, const int64_t i_modifiedMs) {
    m_files.at(i_path).modifiedMs = i_modifiedMs;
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
    // Counted in the file, which outlives the source, so that a test can read
    // it after.
    source->countReadsIn(&found->second.reads);
    return source;
  }

  // Its size, its time, and a hash of all of it: none of which is counted as a
  // read.
  std::expected<std::string, base::Error> identity(
      const std::filesystem::path& i_path) override {
    const auto found = m_files.find(i_path.string());
    if (found == m_files.end()) {
      return std::unexpected(
          base::Error{base::ERROR_CODE_NOT_FOUND, "no such file"});
    }
    const File& file = found->second;
    base::Hash hash;
    hash.add(file.content);
    return std::format("{}:{}:{}", file.content.size(), file.modifiedMs,
                       hash.hex());
  }

 private:
  struct File {
    std::string content;
    uint64_t failOffset = std::numeric_limits<uint64_t>::max();
    std::atomic<uint64_t> reads{0U};
    int64_t modifiedMs = 0;
  };

  // Nodes stay where they are, so a source may count in its file.
  std::map<std::string, File> m_files;
};

}  // namespace iv::logcat
