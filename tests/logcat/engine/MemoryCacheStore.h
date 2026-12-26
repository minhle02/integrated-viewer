#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "MemoryByteSource.h"
#include "iv/ports/CacheStore.h"

namespace iv::logcat {

// A CacheStore of strings, for tests. Its folders are named
// "<source>/<identity>", its locks are flags, and a test can hold one as
// another engine would. Any thread may use it.
class MemoryCacheStore final : public ports::CacheStore {
 public:
  std::unique_ptr<ports::CacheFolder> open(
      const ports::FileRef& i_file,
      const std::string_view i_identity) override {
    const std::filesystem::path& source = i_file.path;
    const std::lock_guard lock(m_mutex);
    if (m_refused) {
      return nullptr;
    }
    const std::string name = nameOf(source, i_identity);
    m_folders.try_emplace(name);
    return std::make_unique<Folder>(*this, name);
  }

  void removeOthers(const ports::FileRef& i_file,
                    const std::string_view i_identity) override {
    const std::lock_guard lock(m_mutex);
    const std::string prefix = i_file.path.string() + "/";
    std::erase_if(m_folders, [&](const auto& i_entry) {
      return i_entry.first.starts_with(prefix) &&
             i_entry.first != nameOf(i_file.path, i_identity) &&
             !i_entry.second.locked;
    });
  }

  // Nothing can be kept from now on.
  void refuse() {
    const std::lock_guard lock(m_mutex);
    m_refused = true;
  }

  // The identities the source has caches of.
  std::vector<std::string> identities(const std::filesystem::path& i_source) {
    const std::lock_guard lock(m_mutex);
    const std::string prefix = i_source.string() + "/";
    std::vector<std::string> found;
    for (const auto& [name, folder] : m_folders) {
      if (name.starts_with(prefix)) {
        found.push_back(name.substr(prefix.size()));
      }
    }
    return found;
  }

  // A file of the only cache of the source.
  std::string content(const std::filesystem::path& i_source,
                      const ports::CacheFile i_file) {
    const std::lock_guard lock(m_mutex);
    return only(i_source).files.at(i_file);
  }
  void setContent(const std::filesystem::path& i_source,
                  const ports::CacheFile i_file, std::string i_content) {
    const std::lock_guard lock(m_mutex);
    only(i_source).files.at(i_file) = std::move(i_content);
  }

  // Holds the lock of a cache as another engine would, until the result goes.
  std::shared_ptr<void> hold(const std::filesystem::path& i_source,
                             const std::string_view i_identity) {
    const std::lock_guard lock(m_mutex);
    const std::string name = nameOf(i_source, i_identity);
    m_folders[name].locked = true;
    // The capture is not const, so that moving the lambda cannot throw.
    return {nullptr, [this, name = std::string(name)](void*) { unlock(name); }};
  }

  // Reads of the packs, from any thread.
  uint64_t packReads() const { return m_packReads; }

 private:
  struct Entry {
    std::array<std::string, ports::CACHE_FILE_MAX> files;
    bool locked = false;
  };

  class Lock final : public ports::WriterLock {
   public:
    Lock(MemoryCacheStore& o_store, std::string i_name)
        : m_store(o_store), m_name(std::move(i_name)) {}
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
    ~Lock() override { m_store.unlock(m_name); }

   private:
    MemoryCacheStore& m_store;
    std::string m_name;
  };

  class Appender final : public ports::AppendFile {
   public:
    Appender(MemoryCacheStore& o_store, std::string i_name,
             const ports::CacheFile i_file)
        : m_store(o_store), m_name(std::move(i_name)), m_file(i_file) {}

    uint64_t size() const override {
      const std::lock_guard lock(m_store.m_mutex);
      return m_store.m_folders.at(m_name).files.at(m_file).size();
    }

    std::expected<void, base::Error> append(
        const std::span<const std::byte> i_bytes) override {
      const std::lock_guard lock(m_store.m_mutex);
      std::string& text = m_store.m_folders.at(m_name).files.at(m_file);
      for (const std::byte byte : i_bytes) {
        text.push_back(static_cast<char>(byte));
      }
      return {};
    }

   private:
    MemoryCacheStore& m_store;
    std::string m_name;
    ports::CacheFile m_file;
  };

  class Folder final : public ports::CacheFolder {
   public:
    Folder(MemoryCacheStore& o_store, std::string i_name)
        : m_store(o_store), m_name(std::move(i_name)) {}

    std::unique_ptr<ports::WriterLock> tryLock() override {
      const std::lock_guard lock(m_store.m_mutex);
      Entry& entry = m_store.m_folders.at(m_name);
      if (entry.locked) {
        return nullptr;
      }
      entry.locked = true;
      return std::make_unique<Lock>(m_store, m_name);
    }

    std::expected<std::unique_ptr<ports::ByteSource>, base::Error> read(
        const ports::CacheFile i_file) override {
      const std::lock_guard lock(m_store.m_mutex);
      auto source = std::make_unique<MemoryByteSource>(
          m_store.m_folders.at(m_name).files.at(i_file));
      if (i_file == ports::CACHE_FILE_PACK) {
        source->countReadsIn(&m_store.m_packReads);
      }
      return source;
    }

    std::expected<std::unique_ptr<ports::AppendFile>, base::Error> append(
        const ports::CacheFile i_file, const uint64_t i_keepBytes) override {
      const std::lock_guard lock(m_store.m_mutex);
      std::string& text = m_store.m_folders.at(m_name).files.at(i_file);
      if (text.size() > i_keepBytes) {
        text.resize(static_cast<size_t>(i_keepBytes));
      }
      return std::make_unique<Appender>(m_store, m_name, i_file);
    }

   private:
    MemoryCacheStore& m_store;
    std::string m_name;
  };

  static std::string nameOf(const std::filesystem::path& i_source,
                            const std::string_view i_identity) {
    return i_source.string() + "/" + std::string(i_identity);
  }

  // The caller holds m_mutex.
  Entry& only(const std::filesystem::path& i_source) {
    const std::string prefix = i_source.string() + "/";
    for (auto& [name, entry] : m_folders) {
      if (name.starts_with(prefix)) {
        return entry;
      }
    }
    throw std::out_of_range("no cache of " + i_source.string());
  }

  void unlock(const std::string& i_name) {
    const std::lock_guard lock(m_mutex);
    if (const auto found = m_folders.find(i_name); found != m_folders.end()) {
      found->second.locked = false;
    }
  }

  mutable std::mutex m_mutex;
  std::map<std::string, Entry> m_folders;
  bool m_refused = false;
  std::atomic<uint64_t> m_packReads{0U};
};

}  // namespace iv::logcat
