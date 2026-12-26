#include <algorithm>
#include <array>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "iv/platform/BrowserFileSystem.h"
#include "iv/platform/ConcatToTemp.h"
#include "iv/platform/OpfsTempFileStore.h"
#include "iv/platform/PickedFiles.h"
#include "iv/platform/RoutedFileSystem.h"
#include "iv/platform/TempFileName.h"
#include "iv/ports/FileRefs.h"

// In FakeOpfs.js. Referring to it puts the fake in place.
extern "C" void ivTestUseFakeOpfs();

namespace iv::platform {
namespace {

// A store of the fake file system.
class Store {
 public:
  Store() : m_store("temp-live-run", "logcat") { ivTestUseFakeOpfs(); }

  OpfsTempFileStore& get() { return m_store; }

 private:
  OpfsTempFileStore m_store;
};

std::span<const std::byte> bytesOf(const std::string_view i_text) {
  return std::as_bytes(std::span(i_text));
}

// What the store's file at i_path holds now.
std::string contentOf(OpfsTempFileStore& o_store,
                      const std::filesystem::path& i_path) {
  auto source = o_store.open({ports::VOLUME_ID_CAPTURES, i_path});
  if (!source) {
    return "no file: " + source.error().message;
  }
  std::vector<std::byte> buffer(static_cast<size_t>((*source)->size()));
  const auto count = (*source)->read(0U, buffer);
  if (!count || *count != buffer.size()) {
    return "cannot read";
  }
  std::string text;
  for (const std::byte byte : buffer) {
    text.push_back(static_cast<char>(byte));
  }
  return text;
}

std::chrono::system_clock::time_point hoursFromNow(const int32_t i_hours) {
  return std::chrono::system_clock::now() + std::chrono::hours(i_hours);
}

TEST_CASE("OpfsTempFileStore makes files that can be read as they grow") {
  Store store;

  auto file = store.get().create();
  REQUIRE(file.has_value());
  const std::filesystem::path path = (*file)->path();

  CHECK(path.parent_path() == "temp-live-run");
  CHECK(TempFileName::isOwn("logcat", path.filename().string()));
  REQUIRE((*file)->append(bytesOf("one\n")).has_value());
  auto early = store.get().open({ports::VOLUME_ID_CAPTURES, path});
  REQUIRE(early.has_value());
  REQUIRE((*file)->append(bytesOf("two\n")).has_value());
  CHECK((*early)->size() == 4U);  // as it was when opened
  CHECK(contentOf(store.get(), path) == "one\ntwo\n");

  std::array<std::byte, 3U> part{};
  const auto read = (*early)->read(1U, part);
  REQUIRE(read.has_value());
  CHECK(*read == 3U);
  CHECK(static_cast<char>(part[0]) == 'n');

  file->reset();
  CHECK(contentOf(store.get(), path) == "one\ntwo\n");  // it stays
}

TEST_CASE("OpfsTempFileStore gives every file a name of its own") {
  Store store;

  auto first = store.get().create();
  auto second = store.get().create();

  REQUIRE(first.has_value());
  REQUIRE(second.has_value());
  CHECK((*first)->path() != (*second)->path());
}

TEST_CASE("OpfsTempFileStore removes a file that nothing was written to") {
  Store store;
  auto file = store.get().create();
  REQUIRE(file.has_value());
  const std::filesystem::path path = (*file)->path();
  REQUIRE((*file)->append({}).has_value());

  file->reset();

  const auto source = store.get().open({ports::VOLUME_ID_CAPTURES, path});
  REQUIRE_FALSE(source.has_value());
  CHECK(source.error().code == base::ERROR_CODE_NOT_FOUND);
}

TEST_CASE("OpfsTempFileStore lists its files with sizes and times") {
  Store store;
  // Nothing was made yet, not even the folder.
  const auto none = store.get().list();
  REQUIRE(none.has_value());
  CHECK(none->empty());

  auto first = store.get().create();
  auto second = store.get().create();
  REQUIRE(first.has_value());
  REQUIRE(second.has_value());
  REQUIRE((*first)->append(bytesOf("one\n")).has_value());
  REQUIRE((*second)->append(bytesOf("three\nlines\n")).has_value());
  // One is closed, and one is still being written.
  second->reset();

  const auto listed = store.get().list();
  REQUIRE(listed.has_value());
  REQUIRE(listed->size() == 2U);
  for (const ports::StoredFile& file : *listed) {
    CHECK(TempFileName::isOwn("logcat", file.name.string()));
    const auto age = std::chrono::system_clock::now() - file.written;
    CHECK(age < std::chrono::hours(1));
    CHECK(age > -std::chrono::hours(1));
    if (file.name == (*first)->path().filename()) {
      CHECK(file.size == 4U);
    } else {
      CHECK(file.size == 12U);
    }
  }
}

TEST_CASE("OpfsTempFileStore removes a file, but not one that is held open") {
  Store store;
  auto closed = store.get().create();
  auto held = store.get().create();
  REQUIRE(closed.has_value());
  REQUIRE(held.has_value());
  const std::filesystem::path closedPath = (*closed)->path();
  const std::filesystem::path heldPath = (*held)->path();
  REQUIRE((*closed)->append(bytesOf("line\n")).has_value());
  REQUIRE((*held)->append(bytesOf("line\n")).has_value());
  closed->reset();

  const auto removed = store.get().remove(closedPath);
  REQUIRE(removed.has_value());
  CHECK(*removed == ports::REMOVE_OUTCOME_REMOVED);
  CHECK_FALSE(
      store.get().open({ports::VOLUME_ID_CAPTURES, closedPath}).has_value());
  const auto again = store.get().remove(closedPath);
  REQUIRE(again.has_value());
  CHECK(*again == ports::REMOVE_OUTCOME_GONE);

  const auto inUse = store.get().remove(heldPath);
  REQUIRE(inUse.has_value());
  CHECK(*inUse == ports::REMOVE_OUTCOME_IN_USE);
  CHECK(contentOf(store.get(), heldPath) == "line\n");
}

TEST_CASE("OpfsTempFileStore says whether a file is still written") {
  Store store;
  auto file = store.get().create();
  REQUIRE(file.has_value());
  REQUIRE((*file)->append(bytesOf("line\n")).has_value());
  const ports::FileRef ref{ports::VOLUME_ID_CAPTURES, (*file)->path()};

  CHECK(store.get().isWritten(ref) == true);
  file->reset();
  // Checked with a handle of its own, as another tab's file is.
  CHECK(store.get().isWritten(ref) == false);
  CHECK(store.get().isWritten(ref) == false);  // the check let it go
  CHECK(contentOf(store.get(), ref.path) == "line\n");

  const auto missing = store.get().isWritten(
      {ports::VOLUME_ID_CAPTURES, ref.path.parent_path() / "none.log"});
  REQUIRE_FALSE(missing.has_value());
}

TEST_CASE("OpfsTempFileStore removes only the files it names, in its folder") {
  Store store;
  CHECK_FALSE(store.get().remove("temp-live-run/notes.txt").has_value());
  CHECK_FALSE(store.get().remove("other/logcat-1.log").has_value());
  CHECK_FALSE(store.get().remove("logcat-1.log").has_value());
}

TEST_CASE("A capture is opened as a file of the captures' volume") {
  Store store;
  auto file = store.get().create();
  REQUIRE(file.has_value());
  const std::string name = (*file)->path().filename().string();
  REQUIRE((*file)->append(bytesOf("one\ntwo\n")).has_value());

  const PickedFiles picked;
  BrowserFileSystem browser(picked);
  RoutedFileSystem files;
  files.route(ports::VOLUME_ID_FILES, browser);
  files.route(ports::VOLUME_ID_CAPTURES, store.get());

  // The path the explorer gives: the folder of the root, and the listed name.
  const ports::FileRef capture{ports::VOLUME_ID_CAPTURES,
                               std::filesystem::path("temp-live-run") / name};
  auto source = files.open(capture);
  REQUIRE(source.has_value());
  std::vector<std::byte> buffer(static_cast<size_t>((*source)->size()));
  REQUIRE((*source)->read(0U, buffer).has_value());
  CHECK(buffer.size() == 8U);
  CHECK(files.identity(capture) == name);
  // A picked file still goes to the browser, which does not know this one.
  CHECK_FALSE(
      files.open({ports::VOLUME_ID_FILES, "/picked/9/other.log"}).has_value());
}

TEST_CASE("A capture still being written is copied to a file to download") {
  Store captures;
  // The files made to be downloaded are in a folder, and a store, of their own.
  OpfsTempFileStore saves("temp-save", "save");

  auto live = captures.get().create();
  auto closed = captures.get().create();
  REQUIRE(live.has_value());
  REQUIRE(closed.has_value());
  REQUIRE((*closed)->append(bytesOf("first\nsecond\n")).has_value());
  const std::filesystem::path closedPath = (*closed)->path();
  closed->reset();
  REQUIRE((*live)->append(bytesOf("one\ntwo\n")).has_value());

  // The one being written is read through its writer, and then goes on.
  const auto joined =
      ConcatToTemp::run(captures.get(),
                        ports::FileRefs::of(ports::VOLUME_ID_CAPTURES,
                                            {closedPath, (*live)->path()}),
                        saves);
  REQUIRE(joined.has_value());
  CHECK(joined->bytes == 21U);
  CHECK(joined->path.parent_path() == std::filesystem::path("temp-save"));
  CHECK(joined->path.filename().string().starts_with("save-"));
  CHECK(contentOf(saves, joined->path) == "first\nsecond\none\ntwo\n");
  REQUIRE((*live)->append(bytesOf("three\n")).has_value());

  // A source that is not there fails, and leaves no file behind.
  const auto missing = ConcatToTemp::run(
      captures.get(),
      ports::FileRefs::of(ports::VOLUME_ID_CAPTURES,
                          {closedPath, "temp-live-run/logcat-1.log"}),
      saves);
  CHECK_FALSE(missing.has_value());
  const auto left = saves.list();
  REQUIRE(left.has_value());
  CHECK(left->size() == 1U);
}

TEST_CASE("OpfsTempFileStore deletes what is old and not held open") {
  Store store;
  // Nothing was made yet, not even the folder.
  CHECK(store.get().removeOlderThan(hoursFromNow(1)).has_value());
  auto closed = store.get().create();
  auto held = store.get().create();
  REQUIRE(closed.has_value());
  REQUIRE(held.has_value());
  const std::filesystem::path closedPath = (*closed)->path();
  const std::filesystem::path heldPath = (*held)->path();
  REQUIRE((*closed)->append(bytesOf("line\n")).has_value());
  REQUIRE((*held)->append(bytesOf("line\n")).has_value());
  closed->reset();

  // Written after this limit.
  CHECK(store.get().removeOlderThan(hoursFromNow(-1)).has_value());
  CHECK(contentOf(store.get(), closedPath) == "line\n");

  CHECK(store.get().removeOlderThan(hoursFromNow(1)).has_value());
  CHECK_FALSE(
      store.get().open({ports::VOLUME_ID_CAPTURES, closedPath}).has_value());
  CHECK(contentOf(store.get(), heldPath) == "line\n");
}

TEST_CASE("OpfsTempFileStore says when there is no room, and keeps the rest") {
  Store store;
  auto file = store.get().create();
  REQUIRE(file.has_value());
  const std::vector<std::byte> large(size_t{3} << 20U);
  REQUIRE((*file)->append(large).has_value());

  const auto full = (*file)->append(large);

  REQUIRE_FALSE(full.has_value());
  CHECK(full.error().message.starts_with("cannot write temp-live-run/"));
  CHECK(full.error().message.ends_with("there is no room left"));
  const auto source =
      store.get().open({ports::VOLUME_ID_CAPTURES, (*file)->path()});
  REQUIRE(source.has_value());
  CHECK((*source)->size() == size_t{4} << 20U);
}

TEST_CASE("OpfsTempFileStore opens only what is in its folder") {
  Store store;

  for (const char* const path :
       {"elsewhere/logcat-1.log", "logcat-1.log", "temp-live-run/missing"}) {
    CAPTURE(path);
    const auto source = store.get().open({ports::VOLUME_ID_CAPTURES, path});
    REQUIRE_FALSE(source.has_value());
    CHECK(source.error().code == base::ERROR_CODE_NOT_FOUND);
  }
}

TEST_CASE("OpfsTempFileStore answers several threads at once") {
  constexpr uint32_t THREAD_COUNT = 4U;
  constexpr uint32_t READ_COUNT = 50U;
  Store store;
  std::string bytes(size_t{1} << 20U, ' ');
  for (size_t index = 0U; index < bytes.size(); ++index) {
    bytes[index] = static_cast<char>('a' + (index % 23U));
  }
  auto file = store.get().create();
  REQUIRE(file.has_value());
  REQUIRE((*file)->append(bytesOf(bytes)).has_value());
  const std::filesystem::path path = (*file)->path();

  std::atomic<uint32_t> wrong = 0U;
  const auto readAll = [&store, &path, &bytes, &wrong] {
    std::vector<std::jthread> threads;
    threads.reserve(THREAD_COUNT);
    for (uint32_t thread = 0U; thread < THREAD_COUNT; ++thread) {
      threads.emplace_back([&store, &path, &bytes, &wrong, thread] {
        const auto source = store.get().open({ports::VOLUME_ID_CAPTURES, path});
        std::vector<std::byte> buffer(4096U);
        for (uint32_t read = 0U; source && read < READ_COUNT; ++read) {
          const size_t offset = ((thread * 7919U) + (read * 104729U)) %
                                (bytes.size() - buffer.size());
          const auto count = (*source)->read(offset, buffer);
          if (!count || *count != buffer.size() ||
              static_cast<char>(buffer.back()) !=
                  bytes[offset + buffer.size() - 1U]) {
            ++wrong;
          }
        }
        wrong += source ? 0U : 1U;
      });
    }
  };  // joins them

  readAll();  // while it is being written
  file->reset();
  readAll();  // and after

  CHECK(wrong == 0U);
}

}  // namespace
}  // namespace iv::platform
