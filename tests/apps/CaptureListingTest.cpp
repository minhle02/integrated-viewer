#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <vector>

#include "CaptureListing.h"

namespace iv::apps {

TEST_CASE("A capture store's files become files of the tree, with sizes") {
  const std::vector<ports::StoredFile> files = {
      {"logcat-2.log", 20U, std::chrono::system_clock::now()},
      {"logcat-1.log", 5U, std::chrono::system_clock::now()}};
  const logcat::FolderListing listing = CaptureListing::of(files);
  REQUIRE(listing.entries.size() == 2U);
  CHECK(listing.entries[0].name == "logcat-2.log");
  CHECK(listing.entries[0].size == 20U);
  CHECK_FALSE(listing.entries[0].folder);
  CHECK(listing.entries[1].name == "logcat-1.log");
}

TEST_CASE("A store with no files gives a folder with nothing in it") {
  CHECK(CaptureListing::of({}).entries.empty());
}

}  // namespace iv::apps
