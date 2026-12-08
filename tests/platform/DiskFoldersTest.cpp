#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <random>
#include <string>
#include <system_error>

#include "iv/platform/DiskFolders.h"

#if !defined(_WIN32)
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace iv::platform {
namespace {

// A folder of its own, removed when the test ends.
class Folder {
 public:
  Folder()
      : m_path(std::filesystem::temp_directory_path() /
               std::format("iv-folders-{}-{}", std::random_device{}(),
                           std::random_device{}())) {
    std::filesystem::create_directories(m_path);
  }
  Folder(const Folder&) = delete;
  Folder& operator=(const Folder&) = delete;
  ~Folder() {
    std::error_code ignored;
    std::filesystem::remove_all(m_path, ignored);
  }

  const std::filesystem::path& path() const { return m_path; }

 private:
  std::filesystem::path m_path;
};

void write(const std::filesystem::path& i_path, const std::string& i_text) {
  std::filesystem::create_directories(i_path.parent_path());
  std::ofstream(i_path, std::ios::binary) << i_text;
}

}  // namespace

TEST_CASE("A folder lists its files with sizes, and its folders") {
  const Folder folder;
  write(folder.path() / "a.log", "12345");
  write(folder.path() / "sub" / "b.log", "1");
  const auto entries = DiskFolders::list(folder.path());
  REQUIRE(entries.has_value());
  REQUIRE(entries->size() == 2U);
  for (const DiskEntry& entry : *entries) {
    if (entry.name == "a.log") {
      REQUIRE(!entry.folder);
      REQUIRE(entry.size == 5U);
    } else {
      REQUIRE(entry.name == "sub");
      REQUIRE(entry.folder);
    }
  }
}

TEST_CASE("A folder that is not there cannot be listed") {
  const Folder folder;
  const auto entries = DiskFolders::list(folder.path() / "missing");
  REQUIRE(!entries.has_value());
  REQUIRE(entries.error().code == base::ERROR_CODE_NOT_FOUND);
}

TEST_CASE("Caches are deleted with all they hold") {
  const Folder folder;
  const auto caches = folder.path() / ".iv_cache";
  write(caches / "a.log" / "x" / "blocks.pack", "data");
  write(caches / "a.log" / "x" / "writer.lock", "");
  write(folder.path() / "a.log", "kept");
  REQUIRE(DiskFolders::removeCaches(caches).has_value());
  REQUIRE(!std::filesystem::exists(caches));
  REQUIRE(std::filesystem::exists(folder.path() / "a.log"));
}

#if !defined(_WIN32)
TEST_CASE("Caches that a window has locked are not deleted") {
  const Folder folder;
  const auto caches = folder.path() / ".iv_cache";
  const auto lock = caches / "a.log" / "x" / "writer.lock";
  write(lock, "");
  write(caches / "a.log" / "x" / "blocks.pack", "data");
  const int held = ::open(lock.c_str(), O_RDWR | O_CLOEXEC);
  REQUIRE(held >= 0);
  REQUIRE(::flock(held, LOCK_EX | LOCK_NB) == 0);
  const auto removed = DiskFolders::removeCaches(caches);
  REQUIRE(!removed.has_value());
  REQUIRE(std::filesystem::exists(caches / "a.log" / "x" / "blocks.pack"));
  ::close(held);
  REQUIRE(DiskFolders::removeCaches(caches).has_value());
}

TEST_CASE("A link in the caches is deleted, and not what it leads to") {
  const Folder folder;
  write(folder.path() / "precious" / "keep.txt", "keep");
  const auto caches = folder.path() / ".iv_cache";
  std::filesystem::create_directories(caches);
  std::filesystem::create_directory_symlink(folder.path() / "precious",
                                            caches / "link");
  REQUIRE(DiskFolders::removeCaches(caches).has_value());
  REQUIRE(!std::filesystem::exists(caches));
  REQUIRE(std::filesystem::exists(folder.path() / "precious" / "keep.txt"));
}
#endif

}  // namespace iv::platform
