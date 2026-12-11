#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "iv/platform/OpfsCacheStore.h"

// In FakeOpfs.js. Referring to it puts the fake in place.
extern "C" void ivTestUseFakeOpfs();

namespace iv::platform {
namespace {

// A store of the fake file system.
class Store {
 public:
  Store() : m_store("iv_cache") { ivTestUseFakeOpfs(); }

  OpfsCacheStore& get() { return m_store; }

 private:
  OpfsCacheStore m_store;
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

TEST_CASE("OpfsCacheStore: files are appended to, and cut to what is kept") {
  Store store;
  const auto cache = store.get().open(
      {ports::VOLUME_ID_FILES, "/picked/1/main.log"}, "abc123");
  REQUIRE(cache != nullptr);
  CHECK(contentOf(*cache, ports::CACHE_FILE_PACK).empty());

  {
    auto pack = cache->append(ports::CACHE_FILE_PACK, 0U);
    REQUIRE(pack.has_value());
    REQUIRE((*pack)->append(bytesOf("one,two,")).has_value());
    CHECK((*pack)->size() == 8U);
    CHECK(contentOf(*cache, ports::CACHE_FILE_PACK) == "one,two,");
  }
  {
    auto pack = cache->append(ports::CACHE_FILE_PACK, 4U);
    REQUIRE(pack.has_value());
    CHECK((*pack)->size() == 4U);
    REQUIRE((*pack)->append(bytesOf("six")).has_value());
  }
  CHECK(contentOf(*cache, ports::CACHE_FILE_PACK) == "one,six");
}

TEST_CASE("OpfsCacheStore: one writer lock at a time") {
  Store store;
  const auto cache = store.get().open(
      {ports::VOLUME_ID_FILES, "/picked/1/main.log"}, "abc123");
  const auto again = store.get().open(
      {ports::VOLUME_ID_FILES, "/picked/2/main.log"}, "abc123");
  REQUIRE(cache != nullptr);
  REQUIRE(again != nullptr);

  auto lock = cache->tryLock();
  REQUIRE(lock != nullptr);
  CHECK(again->tryLock() == nullptr);

  lock.reset();
  CHECK(again->tryLock() != nullptr);
}

// Two files may have one name, from different folders, and the folder of their
// caches is named by it.
TEST_CASE("OpfsCacheStore: a file's cache outlives the check of its namesake") {
  Store store;
  const auto first =
      store.get().open({ports::VOLUME_ID_FILES, "/picked/1/main.log"}, "first");
  const auto second = store.get().open(
      {ports::VOLUME_ID_FILES, "/picked/2/main.log"}, "second");
  REQUIRE(first != nullptr);
  REQUIRE(second != nullptr);
  {
    auto journal = first->append(ports::CACHE_FILE_JOURNAL, 0U);
    REQUIRE(journal.has_value());
    REQUIRE((*journal)->append(bytesOf("j")).has_value());
  }

  store.get().removeOthers({ports::VOLUME_ID_FILES, "/picked/2/main.log"},
                           "second");

  CHECK(contentOf(*first, ports::CACHE_FILE_JOURNAL) == "j");
  store.get().removeAll();
}

TEST_CASE("OpfsCacheStore: all caches are removed, but those in use") {
  Store store;
  const auto old =
      store.get().open({ports::VOLUME_ID_FILES, "/picked/1/main.log"}, "old");
  const auto held =
      store.get().open({ports::VOLUME_ID_FILES, "/picked/1/main.log"}, "held");
  const auto current =
      store.get().open({ports::VOLUME_ID_FILES, "/picked/1/main.log"}, "new");
  const auto other =
      store.get().open({ports::VOLUME_ID_FILES, "/picked/1/other.log"}, "x");
  REQUIRE(old != nullptr);
  REQUIRE(held != nullptr);
  REQUIRE(current != nullptr);
  REQUIRE(other != nullptr);
  for (const auto& cache :
       {old.get(), held.get(), current.get(), other.get()}) {
    auto journal = cache->append(ports::CACHE_FILE_JOURNAL, 0U);
    REQUIRE(journal.has_value());
    REQUIRE((*journal)->append(bytesOf("j")).has_value());
  }
  auto lock = held->tryLock();
  REQUIRE(lock != nullptr);

  store.get().removeAll();

  CHECK(contentOf(*old, ports::CACHE_FILE_JOURNAL).empty());
  CHECK(contentOf(*held, ports::CACHE_FILE_JOURNAL) == "j");
  CHECK(contentOf(*current, ports::CACHE_FILE_JOURNAL).empty());
  CHECK(contentOf(*other, ports::CACHE_FILE_JOURNAL).empty());
  lock.reset();
  store.get().removeAll();
  CHECK(contentOf(*held, ports::CACHE_FILE_JOURNAL).empty());
}

}  // namespace
}  // namespace iv::platform
