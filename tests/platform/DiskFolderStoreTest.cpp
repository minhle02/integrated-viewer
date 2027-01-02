#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <format>
#include <fstream>
#include <random>
#include <string>
#include <system_error>
#include <vector>

#include "iv/platform/DiskFolderStore.h"

namespace iv::platform {
namespace {

// A root that is not made yet, removed when the test ends.
struct Root {
  std::filesystem::path path =
      std::filesystem::temp_directory_path() /
      std::format("iv-folder-store-{}-{}", std::random_device{}(),
                  std::random_device{}());
  DiskFolderStore store{path};

  Root() = default;
  Root(const Root&) = delete;
  Root& operator=(const Root&) = delete;
  ~Root() {
    std::error_code ignored;
    std::filesystem::remove_all(path, ignored);
  }
};

using Names = std::vector<std::filesystem::path>;

}  // namespace

TEST_CASE("DiskFolderStore makes, lists and removes folders") {
  Root root;
  CHECK(root.store.folders({}) == Names{});  // not even the root is there
  CHECK(root.store.makeFolder("remote/1") == true);
  CHECK(root.store.makeFolder("remote/1") == false);
  CHECK(root.store.makeFolder("remote/2") == true);
  CHECK(root.store.folders({}) == Names{"remote"});
  auto made = root.store.folders("remote");
  REQUIRE(made.has_value());
  std::ranges::sort(*made);
  CHECK(*made == Names{"1", "2"});

  const std::filesystem::path file = root.path / "remote/1/a.log";
  std::ofstream(file, std::ios::binary) << "one\n";
  CHECK(root.store.folders("remote/1") == Names{});  // a file is no folder
  CHECK(root.store.files("remote/1") == Names{"a.log"});
  CHECK(root.store.files("remote") == Names{});
  CHECK(root.store.files("none") == Names{});
  const auto opened = root.store.open({ports::VOLUME_ID_TEMP, file});
  REQUIRE(opened.has_value());
  CHECK((*opened)->size() == 4U);
  CHECK(root.store.identity({ports::VOLUME_ID_TEMP, file}).has_value());
}

TEST_CASE("DiskFolderStore removes a folder with what is in it") {
  Root root;
  REQUIRE(root.store.makeFolder("remote/1") == true);
  const std::filesystem::path file = root.path / "remote/1/a.log";
  std::ofstream(file, std::ios::binary) << "one\n";
  CHECK(root.store.removeFolder("remote/1") == ports::REMOVE_OUTCOME_REMOVED);
  CHECK_FALSE(std::filesystem::exists(file));
  CHECK(root.store.removeFolder("remote/1") == ports::REMOVE_OUTCOME_GONE);
}

}  // namespace iv::platform
