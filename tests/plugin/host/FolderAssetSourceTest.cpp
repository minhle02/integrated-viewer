#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <string>
#include <system_error>

#include "PluginTestSupport.h"
#include "iv/plugin/host/FolderAssetSource.h"

namespace iv::plugin {

TEST_CASE("FolderAssetSource: a declared file is ready at once") {
  const TempFolder folder;
  folder.write("plugin/data/keys.txt", "KEY_A 30");
  FolderAssetSource source;

  const auto job = source.open(folder.path() / "plugin", "data/keys.txt");
  REQUIRE(job->status() == ASSET_STATUS_READY);
  const auto data = job->data();
  REQUIRE(data);
  CHECK(data->size() == 8U);
  CHECK(textOf(*data) == "KEY_A 30");

  // A piece from an offset, as a copy reads it.
  std::string piece(3U, '\0');
  CHECK(data->read(6U, std::as_writable_bytes(std::span(piece.data(), 3U))) ==
        2U);
  CHECK(piece.substr(0U, 2U) == "30");
}

TEST_CASE("FolderAssetSource: a missing file, or a folder, is not found") {
  const TempFolder folder;
  folder.write("plugin/data/keys.txt", "x");
  FolderAssetSource source;
  CHECK(source.open(folder.path() / "plugin", "data/none.txt")->status() ==
        ASSET_STATUS_NOT_FOUND);
  CHECK(source.open(folder.path() / "plugin", "data")->status() ==
        ASSET_STATUS_NOT_FOUND);
  CHECK(source.open(folder.path() / "none", "data/keys.txt")->status() ==
        ASSET_STATUS_NOT_FOUND);
}

TEST_CASE("FolderAssetSource: a link out of the folder is not found") {
  const TempFolder folder;
  folder.write("secret.txt", "password");
  folder.write("plugin/panel.lua", "");
  folder.write("plugin/inside.txt", "fine");
  std::error_code error;
  std::filesystem::create_symlink(folder.path() / "secret.txt",
                                  folder.path() / "plugin" / "out.txt", error);
  std::filesystem::create_symlink(folder.path() / "plugin" / "inside.txt",
                                  folder.path() / "plugin" / "in.txt", error);
  if (error) {
    SKIP("this system makes no links: " << error.message());
  }
  FolderAssetSource source;
  CHECK(source.open(folder.path() / "plugin", "out.txt")->status() ==
        ASSET_STATUS_NOT_FOUND);
  const auto inside = source.open(folder.path() / "plugin", "in.txt");
  REQUIRE(inside->status() == ASSET_STATUS_READY);
  CHECK(textOf(*inside->data()) == "fine");
}

}  // namespace iv::plugin
