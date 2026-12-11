#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../MemoryCacheStore.h"
#include "cache/CacheWriter.h"
#include "cache/FileCache.h"

namespace iv::logcat {
namespace {

constexpr std::string_view IDENTITY = "identity";

// The cache of one file in a store in memory, and what takes to check it.
class OneCache {
 public:
  ports::CacheFolder& folder() { return *m_folder; }

  // Whether no writer holds the lock.
  bool lockFree() { return m_folder->tryLock() != nullptr; }

  std::unique_ptr<CacheWriter> writer() {
    auto made = CacheWriter::create(m_folder->tryLock(), *m_folder, IDENTITY);
    REQUIRE(made.has_value());
    return std::move(*made);
  }

  // What a check of a file with no cache finds.
  FileCheck built() {
    FileCheck check;
    check.state = CACHE_STATE_BUILT;
    check.identity = IDENTITY;
    check.writer = writer();
    return check;
  }

  // A cache written here.
  FileCache idle() {
    FileCache cache{CacheUnchecked{}};
    FileCheck check = built();
    cache.found(check);
    return cache;
  }

  // A cache another engine writes.
  static FileCache followed() {
    FileCache cache{CacheUnchecked{}};
    FileCheck check;
    check.state = CACHE_STATE_FOLLOWED;
    check.identity = IDENTITY;
    cache.found(check);
    return cache;
  }

 private:
  MemoryCacheStore m_store;
  std::unique_ptr<ports::CacheFolder> m_folder =
      m_store.open({ports::VOLUME_ID_FILES, "a"}, IDENTITY);
};

template <class State>
bool isIn(const FileCache& i_cache) {
  return std::holds_alternative<State>(i_cache.status());
}

TEST_CASE("FileCache takes what the check found") {
  OneCache one;
  FileCache cache{CacheUnchecked{}};
  FileCheck check;

  SECTION("built") {
    check = one.built();
    cache.found(check);
    CHECK(isIn<CacheIdle>(cache));
    CHECK(cache.isBuilding());
  }
  SECTION("sealed") {
    check.state = CACHE_STATE_SEALED;
    cache.found(check);
    CHECK(isIn<CacheSealed>(cache));
    CHECK_FALSE(cache.isBuilding());
  }
  SECTION("followed") {
    check.state = CACHE_STATE_FOLLOWED;
    cache.found(check);
    CHECK(isIn<CacheFollowing>(cache));
    CHECK_FALSE(cache.isBuilding());
  }
  SECTION("not usable") {
    cache.found(check);
    CHECK(isIn<CacheText>(cache));
  }
}

TEST_CASE("FileCache is writing while a task has its writer") {
  OneCache one;
  FileCache cache = one.idle();
  std::unique_ptr<CacheWriter> writer = cache.startWrite();

  REQUIRE(writer);
  CHECK(isIn<CacheWriting>(cache));
  CHECK(cache.isBuilding());
  CHECK_FALSE(cache.isIdle());

  SECTION("and idle again once written") {
    cache.written(std::move(writer), false);
    CHECK(cache.isIdle());
    CHECK_FALSE(one.lockFree());
  }
  SECTION("and sealed if the block was the last") {
    cache.written(std::move(writer), true);
    CHECK(isIn<CacheSealed>(cache));
    CHECK(one.lockFree());
  }
  SECTION("and given up if the write failed") {
    writer.reset();
    cache.writeFailed();
    CHECK(isIn<CacheText>(cache));
    CHECK(one.lockFree());
  }
}

TEST_CASE("FileCache lets go of the lock when it stops writing") {
  OneCache one;
  FileCache cache = one.idle();
  CHECK_FALSE(one.lockFree());

  SECTION("sealed") {
    cache.seal(10U, "a");
    CHECK(isIn<CacheSealed>(cache));
  }
  SECTION("given up") {
    cache.giveUp();
    CHECK(isIn<CacheText>(cache));
  }
  CHECK(one.lockFree());
}

TEST_CASE("FileCache that is not written here is not sealed or given up") {
  FileCache cache{CacheSealed{}};
  cache.seal(10U, "a");
  cache.giveUp();

  CHECK(isIn<CacheSealed>(cache));
}

TEST_CASE("FileCache follows a cache until its writer seals it") {
  FileCache cache = OneCache::followed();

  cache.grew({BlockRecord{}}, false);
  REQUIRE(isIn<CacheFollowing>(cache));
  CHECK(std::get<CacheFollowing>(cache.status()).records.size() == 1U);

  cache.grew({BlockRecord{}}, true);
  CHECK(isIn<CacheSealed>(cache));
}

TEST_CASE("FileCache takes over from a writer that is gone") {
  OneCache one;
  FileCache cache = OneCache::followed();

  SECTION("and writes from the start if it has read nothing") {
    cache.takeOver(one.folder().tryLock(), one.folder(), "a");
    CHECK(cache.isIdle());
    CHECK_FALSE(one.lockFree());
  }
  SECTION("and gives up if the cache is shorter than what it has read") {
    BlockRecord record;
    record.frameSizes = {1U, 1U, 1U};
    cache.grew({record}, false);

    cache.takeOver(one.folder().tryLock(), one.folder(), "a");
    CHECK(isIn<CacheText>(cache));
    CHECK(one.lockFree());
  }
}

}  // namespace
}  // namespace iv::logcat
