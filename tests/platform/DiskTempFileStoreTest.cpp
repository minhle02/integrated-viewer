#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

#include "iv/platform/DiskCacheStore.h"
#include "iv/platform/DiskTempFileStore.h"

namespace iv::platform {
namespace {

// A folder of its own, removed when the test ends.
class Folder {
 public:
  Folder()
      : m_path(std::filesystem::temp_directory_path() /
               std::format("iv-temp-{}-{}", std::random_device{}(),
                           std::random_device{}())) {}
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

std::span<const std::byte> bytesOf(const std::string_view i_text) {
  return std::as_bytes(std::span(i_text));
}

std::string contentOf(const std::filesystem::path& i_file) {
  std::ifstream stream(i_file, std::ios::binary);
  return {std::istreambuf_iterator<char>(stream),
          std::istreambuf_iterator<char>()};
}

// A file last written this long ago.
std::filesystem::path makeAged(const std::filesystem::path& i_folder,
                               const std::string& i_name,
                               const std::chrono::hours i_age) {
  const std::filesystem::path file = i_folder / i_name;
  std::ofstream(file, std::ios::binary) << "line\n";
  std::filesystem::last_write_time(
      file, std::filesystem::file_time_type::clock::now() - i_age);
  return file;
}

TEST_CASE("DiskTempFileStore makes files that can be read as they grow") {
  const Folder folder;
  DiskTempFileStore store(folder.path() / "temp-live-run", "logcat");

  auto file = store.create();
  REQUIRE(file.has_value());
  const std::filesystem::path path = (*file)->path();

  CHECK(path.parent_path() == folder.path() / "temp-live-run");
  const std::string name = path.filename().string();
  CHECK(name.starts_with("logcat-"));
  CHECK(name.ends_with(".log"));
  CHECK(name.size() == std::string("logcat-.log").size() + 19U);

  REQUIRE((*file)->append(bytesOf("one\n")).has_value());
  auto early = store.open({ports::VOLUME_ID_CAPTURES, path});
  REQUIRE(early.has_value());
  CHECK((*early)->size() == 4U);
  REQUIRE((*file)->append(bytesOf("two\n")).has_value());
  auto later = store.open({ports::VOLUME_ID_CAPTURES, path});
  REQUIRE(later.has_value());
  CHECK((*later)->size() == 8U);

  file->reset();
  CHECK(contentOf(path) == "one\ntwo\n");  // it stays
}

TEST_CASE("DiskTempFileStore gives every file a name of its own") {
  const Folder folder;
  DiskTempFileStore store(folder.path(), "logcat");

  auto first = store.create();
  auto second = store.create();

  REQUIRE(first.has_value());
  REQUIRE(second.has_value());
  CHECK((*first)->path() != (*second)->path());
}

TEST_CASE("DiskTempFileStore removes a file that nothing was written to") {
  const Folder folder;
  DiskTempFileStore store(folder.path(), "logcat");
  auto file = store.create();
  REQUIRE(file.has_value());
  const std::filesystem::path path = (*file)->path();
  REQUIRE((*file)->append({}).has_value());

  file->reset();

  CHECK_FALSE(std::filesystem::exists(path));
}

TEST_CASE("DiskTempFileStore lists its own files with sizes and times") {
  const Folder folder;
  DiskTempFileStore store(folder.path() / "temp-live-run", "logcat");
  // The folder is not made until a file is.
  const auto none = store.list();
  REQUIRE(none.has_value());
  CHECK(none->empty());

  auto file = store.create();
  REQUIRE(file.has_value());
  REQUIRE((*file)->append(bytesOf("one\n")).has_value());
  std::ofstream(folder.path() / "temp-live-run" / "notes.txt", std::ios::binary)
      << "not ours";
  std::filesystem::create_directories(folder.path() / "temp-live-run" /
                                      "logcat-5.log");

  const auto listed = store.list();
  REQUIRE(listed.has_value());
  REQUIRE(listed->size() == 1U);
  CHECK(listed->front().name == (*file)->path().filename());
  CHECK(listed->front().size == 4U);
  const auto age = std::chrono::system_clock::now() - listed->front().written;
  CHECK(age < std::chrono::minutes(1));
  CHECK(age > -std::chrono::minutes(1));
}

TEST_CASE("DiskTempFileStore removes a file with its cache, and says if gone") {
  const Folder folder;
  DiskTempFileStore store(folder.path() / "temp-live-run", "logcat");
  auto file = store.create();
  REQUIRE(file.has_value());
  REQUIRE((*file)->append(bytesOf("line\n")).has_value());
  const std::filesystem::path path = (*file)->path();
  file->reset();
  const auto cache = DiskCacheStore::cachesOf(path) / "identity";
  std::filesystem::create_directories(cache);
  std::ofstream(cache / "blocks.pack", std::ios::binary) << "data";
  const auto other = folder.path() / "temp-live-run" / "logcat-9.log";
  std::ofstream(other, std::ios::binary) << "other";

  const auto removed = store.remove(path);
  REQUIRE(removed.has_value());
  CHECK(*removed == ports::REMOVE_OUTCOME_REMOVED);
  CHECK_FALSE(std::filesystem::exists(path));
  CHECK_FALSE(std::filesystem::exists(DiskCacheStore::cachesOf(path)));
  CHECK(std::filesystem::exists(other));  // not touched
  // A second time, it is gone.
  const auto again = store.remove(path);
  REQUIRE(again.has_value());
  CHECK(*again == ports::REMOVE_OUTCOME_GONE);
}

TEST_CASE(
    "DiskTempFileStore removes only plain files it names, in its folder") {
  const Folder folder;
  const auto folderPath = folder.path() / "temp-live-run";
  std::filesystem::create_directories(folderPath);
  DiskTempFileStore store(folderPath, "logcat");
  std::ofstream(folderPath / "notes.txt", std::ios::binary) << "mine";
  std::filesystem::create_directories(folderPath / "logcat-5.log");
  std::ofstream(folder.path() / "logcat-7.log", std::ios::binary)
      << "elsewhere";
  std::ofstream(folderPath / "target.log", std::ios::binary) << "target";
  std::error_code ignored;
  std::filesystem::create_symlink(folderPath / "target.log",
                                  folderPath / "logcat-8.log", ignored);

  // A name the store does not give.
  CHECK_FALSE(store.remove(folderPath / "notes.txt").has_value());
  CHECK(std::filesystem::exists(folderPath / "notes.txt"));
  // A folder with its kind of name.
  CHECK_FALSE(store.remove(folderPath / "logcat-5.log").has_value());
  CHECK(std::filesystem::exists(folderPath / "logcat-5.log"));
  // Right name, other folder.
  CHECK_FALSE(store.remove(folder.path() / "logcat-7.log").has_value());
  CHECK(std::filesystem::exists(folder.path() / "logcat-7.log"));
  // A link is not removed, nor what it leads to.
  if (!ignored) {
    CHECK_FALSE(store.remove(folderPath / "logcat-8.log").has_value());
    CHECK(std::filesystem::exists(folderPath / "target.log"));
  }
  // The folder spelled another way is the same folder.
  std::ofstream(folderPath / "logcat-6.log", std::ios::binary) << "x";
  const auto spelled = store.remove(folderPath / "." / "logcat-6.log");
  REQUIRE(spelled.has_value());
  CHECK(*spelled == ports::REMOVE_OUTCOME_REMOVED);
}

// Not in the web build: Emscripten's file system has no locks, and the web
// keeps its captures in OpfsTempFileStore, which has a test of its own.
#if !defined(__EMSCRIPTEN__)
TEST_CASE("DiskTempFileStore says whether a file is still written") {
  const Folder folder;
  DiskTempFileStore store(folder.path(), "logcat");
  auto file = store.create();
  REQUIRE(file.has_value());
  REQUIRE((*file)->append(bytesOf("line\n")).has_value());
  const ports::FileRef ref{ports::VOLUME_ID_CAPTURES, (*file)->path()};

  CHECK(store.isWritten(ref) == true);
  // Another store of the folder, as another window has, sees it too, and the
  // check does not take the lock away.
  DiskTempFileStore other(folder.path(), "logcat");
  CHECK(other.isWritten(ref) == true);
  CHECK(store.isWritten(ref) == true);
  // The file can still be read while it is held.
  CHECK(contentOf(ref.path) == "line\n");

  file->reset();
  CHECK(other.isWritten(ref) == false);
  const auto missing =
      other.isWritten({ports::VOLUME_ID_CAPTURES, folder.path() / "none.log"});
  REQUIRE_FALSE(missing.has_value());
}
#endif

TEST_CASE("DiskTempFileStore deletes only its own files that are old") {
  const Folder folder;
  std::filesystem::create_directories(folder.path() / "logcat-5.log");
  DiskTempFileStore store(folder.path(), "logcat");
  const std::chrono::hours old{73};
  const std::chrono::hours young{71};
  const auto aged = makeAged(folder.path(), "logcat-100.log", old);
  const auto recent = makeAged(folder.path(), "logcat-200.log", young);
  // Old, but not names the store gives.
  const auto others = {
      makeAged(folder.path(), "logcat-.log", old),
      makeAged(folder.path(), "logcat-12a.log", old),
      makeAged(folder.path(), "logcat-12.txt", old),
      makeAged(folder.path(), "other-12.log", old),
      makeAged(folder.path(), "notes.log", old),
  };

  // Their caches, as a stream makes them.
  const std::filesystem::path agedCache =
      folder.path() / ".iv_cache" / aged.filename() / aged.filename();
  const std::filesystem::path recentCache =
      folder.path() / ".iv_cache" / recent.filename() / recent.filename();
  std::filesystem::create_directories(agedCache);
  std::filesystem::create_directories(recentCache);

  const auto removed = store.removeOlderThan(std::chrono::system_clock::now() -
                                             std::chrono::hours(72));

  CHECK(removed.has_value());
  CHECK_FALSE(std::filesystem::exists(aged));
  CHECK(std::filesystem::exists(recent));
  CHECK_FALSE(std::filesystem::exists(agedCache.parent_path()));
  CHECK(std::filesystem::exists(recentCache));
  for (const std::filesystem::path& other : others) {
    CAPTURE(other);
    CHECK(std::filesystem::exists(other));
  }
  CHECK(std::filesystem::is_directory(folder.path() / "logcat-5.log"));
}

TEST_CASE("DiskTempFileStore has nothing to delete before its folder is made") {
  const Folder folder;
  DiskTempFileStore store(folder.path() / "missing", "logcat");

  CHECK(store.removeOlderThan(std::chrono::system_clock::now()).has_value());
  CHECK_FALSE(std::filesystem::exists(folder.path() / "missing"));
}

TEST_CASE("DiskTempFileStore says why it cannot make a file") {
  const Folder folder;
  std::filesystem::create_directories(folder.path());
  std::ofstream(folder.path() / "file", std::ios::binary) << "in the way\n";
  DiskTempFileStore store(folder.path() / "file" / "temp-live-run", "logcat");

  const auto file = store.create();

  REQUIRE_FALSE(file.has_value());
  CHECK(file.error().message.starts_with("cannot make the folder"));
}

}  // namespace
}  // namespace iv::platform
