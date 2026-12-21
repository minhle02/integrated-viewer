#pragma once

// A store of captures in memory.

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "MemoryByteSource.h"
#include "iv/ports/TempFileStore.h"

namespace iv::logcat {

// Temporary files that are strings, named logcat-1.log and so on.
class MemoryTempFileStore final : public ports::TempFileStore {
 public:
  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const ports::FileRef& i_file) override {
    const std::lock_guard lock(m_mutex);
    const auto found = m_files.find(i_file.path.string());
    if (found == m_files.end()) {
      return std::unexpected(
          base::Error{base::ERROR_CODE_NOT_FOUND, "no such file"});
    }
    return std::make_unique<MemoryByteSource>(found->second.content);
  }

  std::expected<std::unique_ptr<ports::TempFile>, base::Error> create()
      override {
    const std::lock_guard lock(m_mutex);
    if (m_broken) {
      return std::unexpected(
          base::Error{base::ERROR_CODE_IO, "cannot make a file"});
    }
    std::filesystem::path path = std::format("logcat-{}.log", ++m_count);
    Entry& entry = m_files[path.string()];
    entry.open = true;
    return std::make_unique<File>(*this, std::move(path), entry);
  }

  std::expected<std::vector<ports::StoredFile>, base::Error> list() override {
    return std::vector<ports::StoredFile>{};
  }
  std::expected<ports::RemoveOutcome, base::Error> remove(
      const std::filesystem::path& /*i_path*/) override {
    return ports::REMOVE_OUTCOME_GONE;
  }

  std::expected<void, base::Error> removeOlderThan(
      const std::chrono::system_clock::time_point /*i_limit*/) override {
    return {};
  }

  std::expected<bool, base::Error> isWritten(
      const ports::FileRef& i_file) override {
    const std::lock_guard lock(m_mutex);
    const auto found = m_files.find(i_file.path.string());
    if (found == m_files.end()) {
      return std::unexpected(
          base::Error{base::ERROR_CODE_NOT_FOUND, "no such file"});
    }
    return found->second.open.load();
  }

  // A file as another window left it: there, and written no more.
  void put(const std::string& i_name, const std::string& i_content) {
    const std::lock_guard lock(m_mutex);
    m_files[i_name].content = i_content;
  }

  // Adds to a file as another window's stream would.
  void add(const std::string& i_name, const std::string& i_bytes) {
    const std::lock_guard lock(m_mutex);
    m_files[i_name].content += i_bytes;
  }

  // No new file can be made.
  void breakCreating() {
    const std::lock_guard lock(m_mutex);
    m_broken = true;
  }

  // Appending fails once a file would be longer than this.
  void limit(const size_t i_size) {
    const std::lock_guard lock(m_mutex);
    m_limit = i_size;
  }

  std::string content(const std::string& i_name) {
    const std::lock_guard lock(m_mutex);
    const auto found = m_files.find(i_name);
    return found == m_files.end() ? std::string() : found->second.content;
  }

  // A file closed with nothing in it is as good as gone.
  bool has(const std::string& i_name) {
    const std::lock_guard lock(m_mutex);
    const auto found = m_files.find(i_name);
    return found != m_files.end() &&
           (found->second.open || !found->second.content.empty());
  }

 private:
  struct Entry {
    std::string content;
    std::atomic<bool> open{false};  // being written
  };

  class File final : public ports::TempFile {
   public:
    File(MemoryTempFileStore& i_store, std::filesystem::path i_path,
         Entry& i_entry)
        : m_store(i_store), m_path(std::move(i_path)), m_entry(i_entry) {}
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    ~File() override { m_entry.open = false; }

    const std::filesystem::path& path() const override { return m_path; }

    std::expected<void, base::Error> append(
        const std::span<const std::byte> i_bytes) override {
      return m_store.append(m_path.string(), i_bytes);
    }

   private:
    MemoryTempFileStore& m_store;
    std::filesystem::path m_path;
    Entry& m_entry;  // a map keeps its entries where they are
  };

  std::expected<void, base::Error> append(
      const std::string& i_name, const std::span<const std::byte> i_bytes) {
    const std::lock_guard lock(m_mutex);
    std::string& content = m_files[i_name].content;
    if (content.size() + i_bytes.size() > m_limit) {
      return std::unexpected(base::Error{base::ERROR_CODE_IO, "no space left"});
    }
    for (const std::byte byte : i_bytes) {
      content.push_back(static_cast<char>(byte));
    }
    return {};
  }

  std::mutex m_mutex;
  std::map<std::string, Entry> m_files;
  uint32_t m_count = 0U;
  size_t m_limit = std::numeric_limits<size_t>::max();
  bool m_broken = false;
};

}  // namespace iv::logcat
