#include <catch2/catch_test_macros.hpp>
#include <filesystem>

#include "TempFolder.h"
#include "iv/host/RootedCacheStore.h"
#include "iv/host/VolumeCacheStore.h"
#include "iv/platform/DiskCacheStore.h"

namespace iv::host {

TEST_CASE("VolumeCacheStore: each volume keeps its caches its own way",
          "[host][cache]") {
  const TempFolder folder;
  platform::DiskCacheStore disk;
  RootedCacheStore rooted(disk, folder.path() / "caches");
  VolumeCacheStore store({.files = &disk, .host = &rooted});

  SECTION("a file of the machine is cached beside it") {
    const auto path = folder.write("mine/own.log", "x\n");
    CHECK(store.open({ports::VOLUME_ID_FILES, path}, "id1") != nullptr);
    CHECK(std::filesystem::exists(folder.path() / "mine" / ".iv_cache" /
                                  "own.log"));
  }
  SECTION("a file of the host is cached under the folder, by its name") {
    CHECK(store.open({ports::VOLUME_ID_HOST, "T1/a.log"}, "id1") != nullptr);
    CHECK(std::filesystem::exists(folder.path() / "caches" / "T1" /
                                  ".iv_cache" / "a.log"));
  }
  SECTION("a capture is cached beside it, if the volume has a store") {
    VolumeCacheStore streaming({.captures = &disk});
    const auto path = folder.write("captures/logcat-1.log", "x\n");
    CHECK(streaming.open({ports::VOLUME_ID_CAPTURES, path}, "id1") != nullptr);
    CHECK(std::filesystem::exists(folder.path() / "captures" / ".iv_cache" /
                                  "logcat-1.log"));
    CHECK(streaming.open({ports::VOLUME_ID_FILES, path}, "id1") == nullptr);
  }
  SECTION("a volume that has no store gets no cache") {
    CHECK(store.open({ports::VOLUME_ID_CAPTURES, "x/a.log"}, "id1") == nullptr);
    VolumeCacheStore none({});
    CHECK(none.open({ports::VOLUME_ID_FILES, folder.path() / "a.log"}, "id1") ==
          nullptr);
    CHECK(none.open({ports::VOLUME_ID_HOST, "T1/a.log"}, "id1") == nullptr);
    none.removeOthers({ports::VOLUME_ID_HOST, "T1/a.log"}, "id1");  // no harm
  }
}

}  // namespace iv::host
