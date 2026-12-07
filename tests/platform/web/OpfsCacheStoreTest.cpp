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
  const auto cache = store.get().open("/picked/1/main.log", "abc123");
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
  const auto cache = store.get().open("/picked/1/main.log", "abc123");
  const auto again = store.get().open("/picked/2/main.log", "abc123");
  REQUIRE(cache != nullptr);
  REQUIRE(again != nullptr);

  auto lock = cache->tryLock();
  REQUIRE(lock != nullptr);
  CHECK(again->tryLock() == nullptr);

  lock.reset();
  CHECK(again->tryLock() != nullptr);
}

TEST_CASE("OpfsCacheStore: other identities and all caches are removed") {
  Store store;
  const auto old = store.get().open("/picked/1/main.log", "old");
  const auto held = store.get().open("/picked/1/main.log", "held");
  const auto current = store.get().open("/picked/1/main.log", "new");
  const auto other = store.get().open("/picked/1/other.log", "x");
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

  store.get().removeOthers("/picked/1/main.log", "new");

  CHECK(contentOf(*old, ports::CACHE_FILE_JOURNAL).empty());
  CHECK(contentOf(*held, ports::CACHE_FILE_JOURNAL) == "j");
  CHECK(contentOf(*current, ports::CACHE_FILE_JOURNAL) == "j");

  store.get().removeAll();

  CHECK(contentOf(*held, ports::CACHE_FILE_JOURNAL) == "j");
  CHECK(contentOf(*current, ports::CACHE_FILE_JOURNAL).empty());
  CHECK(contentOf(*other, ports::CACHE_FILE_JOURNAL).empty());
  lock.reset();
  store.get().removeAll();
  CHECK(contentOf(*held, ports::CACHE_FILE_JOURNAL).empty());
}

}  // namespace
}  // namespace iv::platform
