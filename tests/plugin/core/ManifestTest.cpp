#include <catch2/catch_test_macros.hpp>
#include <format>
#include <string>
#include <vector>

#include "iv/plugin/core/Manifest.h"

namespace iv::plugin {
namespace {

// A manifest with the needed keys, and more lines after them.
std::string withEntry(const std::string& i_more = {}) {
  return "name = \"a\"\nentry_point = \"main.lua\"\nfiles = [\"main.lua\"]\n" +
         i_more;
}

}  // namespace

TEST_CASE("Manifest: a full file gives each field") {
  const auto manifest = ManifestParser::parse(
      "name = \"aaos\"\ntitle = \"AAOS controls\"\n"
      "entry_point = \"main.lua\"\n"
      "files = [\"main.lua\", \"src/keys.lua\"]\n"
      "assets = [\"bin/server.apk\"]\n");
  REQUIRE(manifest.has_value());
  CHECK(manifest->name == "aaos");
  CHECK(manifest->title == "AAOS controls");
  CHECK(manifest->entryPoint == "main.lua");
  CHECK(manifest->files ==
        std::vector<std::string>{"main.lua", "src/keys.lua"});
  CHECK(manifest->hasFile("src/keys.lua"));
  CHECK_FALSE(manifest->hasFile("keys.lua"));
  CHECK(manifest->assets == std::vector<std::string>{"bin/server.apk"});
}

TEST_CASE("Manifest: the title is the name when the file gives none") {
  const auto manifest = ManifestParser::parse(withEntry());
  REQUIRE(manifest.has_value());
  CHECK(manifest->title == "a");
  CHECK(manifest->assets.empty());
}

TEST_CASE("Manifest: a missing or bad name is refused") {
  CHECK_FALSE(ManifestParser::parse("entry_point = \"m.lua\"\nfiles = "
                                    "[\"m.lua\"]\n")
                  .has_value());
  for (const char* const name : {"", "a b", "a/b", "Abc", "a_b"}) {
    INFO(name);
    CHECK_FALSE(
        ManifestParser::parse(std::format("name = \"{}\"\nentry_point = "
                                          "\"m.lua\"\nfiles = [\"m.lua\"]\n",
                                          name))
            .has_value());
  }
  CHECK(ManifestParser::isValidName("abc-12"));
  CHECK_FALSE(ManifestParser::isValidName("Abc"));
}

TEST_CASE("Manifest: the keys of the old manifests say what took their place") {
  const auto id = ManifestParser::parse("id = \"a\"\n");
  REQUIRE_FALSE(id.has_value());
  CHECK(id.error().message ==
        "plugin.toml: \"id\" is gone; use the key \"name\"");
  const auto api = ManifestParser::parse(withEntry("api = 2\n"));
  REQUIRE_FALSE(api.has_value());
  CHECK(api.error().message ==
        "plugin.toml: \"api\" is gone; use nothing: there is one API");
  const auto entry = ManifestParser::parse(withEntry("entry = \"m.lua\"\n"));
  REQUIRE_FALSE(entry.has_value());
  CHECK(entry.error().message ==
        "plugin.toml: \"entry\" is gone; use the key \"entry_point\"");
}

TEST_CASE("Manifest: an unknown key is refused") {
  const auto manifest = ManifestParser::parse(withEntry("color = 3\n"));
  REQUIRE_FALSE(manifest.has_value());
  CHECK(manifest.error().message == "plugin.toml: unknown key \"color\"");
}

TEST_CASE("Manifest: the entry point must be one of the files") {
  const auto missing =
      ManifestParser::parse("name = \"a\"\nfiles = [\"m.lua\"]\n");
  REQUIRE_FALSE(missing.has_value());
  CHECK(missing.error().message == "plugin.toml: entry_point is missing");
  const auto other = ManifestParser::parse(
      "name = \"a\"\nentry_point = \"x.lua\"\nfiles = [\"m.lua\"]\n");
  REQUIRE_FALSE(other.has_value());
  CHECK(other.error().message ==
        "plugin.toml: entry_point \"x.lua\" must be in files");
}

TEST_CASE("Manifest: text that is not TOML is refused with its line") {
  const auto manifest = ManifestParser::parse("name = \"a\"\nfiles = = 1\n");
  REQUIRE_FALSE(manifest.has_value());
  CHECK(manifest.error().message.find("line 2") != std::string::npos);
}

TEST_CASE("Manifest: a file or an asset that leaves the plugin is refused") {
  for (const char* const path : {"../k.txt", "/etc/k", "a//b", "a/./b", "a/",
                                 "", "a\\\\b", "a b", "a/../b"}) {
    INFO(path);
    const auto asset = ManifestParser::parse(
        withEntry(std::string("assets = [\"") + path + "\"]\n"));
    REQUIRE_FALSE(asset.has_value());
    CHECK(asset.error().message ==
          "plugin.toml: assets must be paths in the plugin, such as "
          "\"src/a.lua\"");
    const auto file = ManifestParser::parse(
        std::string(
            "name = \"a\"\nentry_point = \"m.lua\"\nfiles = [\"m.lua\", \"") +
        path + "\"]\n");
    CHECK_FALSE(file.has_value());
  }
  CHECK_FALSE(
      ManifestParser::parse(withEntry("assets = \"k.txt\"\n")).has_value());
}

TEST_CASE("Manifest: at most 64 assets, each once") {
  const auto twice =
      ManifestParser::parse(withEntry("assets = [\"k\", \"k\"]\n"));
  REQUIRE_FALSE(twice.has_value());
  CHECK(twice.error().message == "plugin.toml: at most 64 assets, each once");

  std::string list;
  for (int index = 0; index < 65; ++index) {
    list += std::format("\"f{}\", ", index);
  }
  const auto many =
      ManifestParser::parse(withEntry("assets = [" + list + "]\n"));
  REQUIRE_FALSE(many.has_value());
  CHECK(many.error().message == "plugin.toml: at most 64 assets, each once");
}

}  // namespace iv::plugin
