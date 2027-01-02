#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "iv/platform/OpfsFolderStore.h"
#include "iv/platform/OpfsTempFileStore.h"

// In FakeOpfs.js. Referring to it puts the fake in place.
extern "C" void ivTestUseFakeOpfs();

namespace iv::platform {
namespace {

using Names = std::vector<std::filesystem::path>;

// The folders, and a store on the same thread that writes files into one of
// them, as a Worker would: the fake is of one thread.
struct Stores {
  OpfsTempFileStore worker{"temp-plugin/remote/1", "log"};
  OpfsFolderStore folders{"temp-plugin", worker};

  Stores() { ivTestUseFakeOpfs(); }
};

std::span<const std::byte> bytesOf(const std::string& i_text) {
  return std::as_bytes(std::span(i_text));
}

}  // namespace

TEST_CASE("OpfsFolderStore makes, lists and removes folders") {
  Stores stores;
  CHECK(stores.folders.folders({}) == Names{});
  CHECK(stores.folders.makeFolder("remote/1") == true);
  CHECK(stores.folders.makeFolder("remote/1") == false);
  CHECK(stores.folders.folders({}) == Names{"remote"});
  CHECK(stores.folders.folders("remote") == Names{"1"});
  CHECK(stores.folders.removeFolder("remote/1") ==
        ports::REMOVE_OUTCOME_REMOVED);
  CHECK(stores.folders.removeFolder("remote/1") == ports::REMOVE_OUTCOME_GONE);
  CHECK(stores.folders.folders("remote") == Names{});
}

TEST_CASE("OpfsFolderStore opens a file in a folder of a folder") {
  Stores stores;
  REQUIRE(stores.folders.makeFolder("remote/1") == true);
  auto file = stores.worker.create();
  REQUIRE(file.has_value());
  const std::filesystem::path path = (*file)->path();
  const std::string text = "one\ntwo\n";
  REQUIRE((*file)->append(bytesOf(text)).has_value());

  CHECK(stores.folders.files("remote/1") == Names{path.filename()});
  CHECK(stores.folders.files("remote") == Names{});

  // While a writer holds the file, its folder stays.
  CHECK(stores.folders.removeFolder("remote/1") ==
        ports::REMOVE_OUTCOME_IN_USE);
  file->reset();

  const auto opened = stores.folders.open({ports::VOLUME_ID_TEMP, path});
  REQUIRE(opened.has_value());
  CHECK((*opened)->size() == text.size());
  std::vector<std::byte> bytes(3U);
  CHECK((*opened)->read(4U, bytes) == 3U);
  CHECK(static_cast<char>(bytes[0]) == 't');

  const auto identity = stores.folders.identity({ports::VOLUME_ID_TEMP, path});
  REQUIRE(identity.has_value());
  CHECK(identity->starts_with("temp-plugin-remote-1-8-"));

  CHECK(stores.folders.removeFolder("remote/1") ==
        ports::REMOVE_OUTCOME_REMOVED);
  CHECK_FALSE(stores.folders.open({ports::VOLUME_ID_TEMP, path}).has_value());
  CHECK_FALSE(
      stores.folders.identity({ports::VOLUME_ID_TEMP, path}).has_value());
}

TEST_CASE("OpfsFolderStore opens nothing outside its root") {
  Stores stores;
  for (const char* const path :
       {"temp-save/a.log", "temp-plugin/../temp-save/a.log", "a.log", ""}) {
    INFO(path);
    const auto opened = stores.folders.open({ports::VOLUME_ID_TEMP, path});
    REQUIRE_FALSE(opened.has_value());
    CHECK(opened.error().code == base::ERROR_CODE_NOT_FOUND);
  }
}

}  // namespace iv::platform
