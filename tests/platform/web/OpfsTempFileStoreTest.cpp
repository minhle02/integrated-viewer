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

#include "iv/platform/OpfsTempFileStore.h"
#include "iv/platform/TempFileName.h"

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
  auto source = o_store.open(i_path);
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
  auto early = store.get().open(path);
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

  const auto source = store.get().open(path);
  REQUIRE_FALSE(source.has_value());
  CHECK(source.error().code == base::ERROR_CODE_NOT_FOUND);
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
  CHECK_FALSE(store.get().open(closedPath).has_value());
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
  const auto source = store.get().open((*file)->path());
  REQUIRE(source.has_value());
  CHECK((*source)->size() == size_t{4} << 20U);
}

TEST_CASE("OpfsTempFileStore opens only what is in its folder") {
  Store store;

  for (const char* const path :
       {"elsewhere/logcat-1.log", "logcat-1.log", "temp-live-run/missing"}) {
    CAPTURE(path);
    const auto source = store.get().open(path);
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
        const auto source = store.get().open(path);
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
