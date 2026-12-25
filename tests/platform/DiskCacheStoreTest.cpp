#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <memory>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "iv/platform/DiskCacheStore.h"

#if !defined(_WIN32)
#include <sys/wait.h>
#include <unistd.h>

#include <csignal>
#endif

namespace iv::platform {
namespace {

// A folder of its own with a source file in it, removed when the test ends.
class Folder {
 public:
  Folder()
      : m_path(std::filesystem::temp_directory_path() /
               std::format("iv-cache-{}-{}", std::random_device{}(),
                           std::random_device{}())) {
    std::filesystem::create_directories(m_path);
    std::ofstream(source(), std::ios::binary)
        << "11-29 09:21:04.101  1277  1356 D MNLD    : a\n";
  }
  Folder(const Folder&) = delete;
  Folder& operator=(const Folder&) = delete;
  ~Folder() {
    std::error_code ignored;
    std::filesystem::permissions(m_path, std::filesystem::perms::owner_all,
                                 ignored);
    std::filesystem::remove_all(m_path, ignored);
  }

  const std::filesystem::path& path() const { return m_path; }
  std::filesystem::path source() const { return m_path / "main.log"; }

 private:
  std::filesystem::path m_path;
};

std::span<const std::byte> bytesOf(const std::string_view i_text) {
  return std::as_bytes(std::span(i_text));
}

std::string contentOf(ports::CacheFolder& o_folder,
                      const ports::CacheFile i_file) {
  auto source = o_folder.read(i_file);
  REQUIRE(source.has_value());
  std::vector<std::byte> buffer(static_cast<size_t>((*source)->size()));
  if (!buffer.empty()) {
    REQUIRE((*source)->read(0U, buffer).value_or(0U) == buffer.size());
  }
  std::string text;
  for (const std::byte byte : buffer) {
    text.push_back(static_cast<char>(byte));
  }
  return text;
}

TEST_CASE("DiskCacheStore: the folder is beside the source, by identity") {
  const Folder folder;
  DiskCacheStore store;

  const auto cache =
      store.open({ports::VOLUME_ID_FILES, folder.source()}, "abc123");

  REQUIRE(cache != nullptr);
  CHECK(DiskCacheStore::cachesOf(folder.source()) ==
        folder.path() / ".iv_cache" / "main.log");
  CHECK(std::filesystem::is_directory(folder.path() / ".iv_cache" / "main.log" /
                                      "abc123"));
}

TEST_CASE("DiskCacheStore: files are appended to, and cut to what is kept") {
  const Folder folder;
  DiskCacheStore store;
  const auto cache =
      store.open({ports::VOLUME_ID_FILES, folder.source()}, "abc123");
  REQUIRE(cache != nullptr);
  CHECK(contentOf(*cache, ports::CACHE_FILE_JOURNAL).empty());

  {
    auto journal = cache->append(ports::CACHE_FILE_JOURNAL, 0U);
    REQUIRE(journal.has_value());
    REQUIRE((*journal)->append(bytesOf("one,two,")).has_value());
    CHECK((*journal)->size() == 8U);
    // A reader opened now sees what was written.
    CHECK(contentOf(*cache, ports::CACHE_FILE_JOURNAL) == "one,two,");
  }
  {
    auto journal = cache->append(ports::CACHE_FILE_JOURNAL, 4U);
    REQUIRE(journal.has_value());
    CHECK((*journal)->size() == 4U);
    REQUIRE((*journal)->append(bytesOf("six")).has_value());
  }
  CHECK(contentOf(*cache, ports::CACHE_FILE_JOURNAL) == "one,six");
  CHECK(contentOf(*cache, ports::CACHE_FILE_PACK).empty());
}

// On Windows a name outside the system's code page once kept the cache from
// being written: its files were opened by narrow name. The emoji is in no
// code page, Korean ones included.
TEST_CASE("DiskCacheStore: a source named in Korean has a cache") {
  const Folder folder;
  const std::filesystem::path inside = folder.path() / u8"로그 😀";
  std::filesystem::create_directories(inside);
  const std::filesystem::path source = inside / u8"한글.log";
  std::ofstream(source, std::ios::binary)
      << "11-29 09:21:04.101  1277  1356 D MNLD    : a\n";
  DiskCacheStore store;

  const auto cache = store.open({ports::VOLUME_ID_FILES, source}, "abc123");

  REQUIRE(cache != nullptr);
  CHECK(cache->tryLock() != nullptr);
  {
    auto pack = cache->append(ports::CACHE_FILE_PACK, 0U);
    REQUIRE(pack.has_value());
    REQUIRE((*pack)->append(bytesOf("블록")).has_value());
  }
  CHECK(contentOf(*cache, ports::CACHE_FILE_PACK) == "블록");
  CHECK(std::filesystem::is_regular_file(inside / ".iv_cache" / u8"한글.log" /
                                         "abc123" / "blocks.pack"));
}

TEST_CASE("DiskCacheStore: one writer lock at a time, also in one process") {
  const Folder folder;
  DiskCacheStore store;
  const auto cache =
      store.open({ports::VOLUME_ID_FILES, folder.source()}, "abc123");
  const auto again =
      store.open({ports::VOLUME_ID_FILES, folder.source()}, "abc123");
  REQUIRE(cache != nullptr);
  REQUIRE(again != nullptr);

  auto lock = cache->tryLock();
  REQUIRE(lock != nullptr);
  CHECK(again->tryLock() == nullptr);
  CHECK(cache->tryLock() == nullptr);

  lock.reset();
  CHECK(again->tryLock() != nullptr);
}

#if !defined(_WIN32)
TEST_CASE("DiskCacheStore: a folder that cannot be written gives no cache") {
  const Folder folder;
  std::filesystem::permissions(
      folder.path(),
      std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec);
  DiskCacheStore store;

  // Root may write anywhere, so this says nothing when run as root.
  if (::geteuid() != 0) {
    CHECK(store.open({ports::VOLUME_ID_FILES, folder.source()}, "abc123") ==
          nullptr);
  }
}

TEST_CASE("DiskCacheStore: the lock of a process that dies is let go") {
  const Folder folder;
  DiskCacheStore store;
  const auto cache =
      store.open({ports::VOLUME_ID_FILES, folder.source()}, "abc123");
  REQUIRE(cache != nullptr);

  int ready[2] = {-1, -1};
  REQUIRE(::pipe(ready) == 0);
  const pid_t child = ::fork();
  REQUIRE(child >= 0);
  if (child == 0) {
    // The child holds the lock until it is killed.
    const auto held = cache->tryLock();
    const char answer = held != nullptr ? 'y' : 'n';
    [[maybe_unused]] const auto written = ::write(ready[1], &answer, 1U);
    while (true) {
      ::pause();
    }
  }
  ::close(ready[1]);
  char answer = 0;
  REQUIRE(::read(ready[0], &answer, 1U) == 1);
  ::close(ready[0]);
  REQUIRE(answer == 'y');
  CHECK(cache->tryLock() == nullptr);

  ::kill(child, SIGKILL);
  int status = 0;
  ::waitpid(child, &status, 0);

  CHECK(cache->tryLock() != nullptr);
}
#endif

TEST_CASE(
    "DiskCacheStore: caches of other identities are removed, unless held") {
  const Folder folder;
  DiskCacheStore store;
  const auto old = store.open({ports::VOLUME_ID_FILES, folder.source()}, "old");
  const auto held =
      store.open({ports::VOLUME_ID_FILES, folder.source()}, "held");
  const auto current =
      store.open({ports::VOLUME_ID_FILES, folder.source()}, "new");
  REQUIRE(old != nullptr);
  REQUIRE(held != nullptr);
  REQUIRE(current != nullptr);
  const auto lock = held->tryLock();
  REQUIRE(lock != nullptr);

  store.removeOthers({ports::VOLUME_ID_FILES, folder.source()}, "new");

  const std::filesystem::path caches =
      DiskCacheStore::cachesOf(folder.source());
  CHECK_FALSE(std::filesystem::exists(caches / "old"));
  CHECK(std::filesystem::exists(caches / "held"));
  CHECK(std::filesystem::exists(caches / "new"));
}

}  // namespace
}  // namespace iv::platform
