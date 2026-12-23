#include <catch2/catch_test_macros.hpp>

#include "iv/plugin/core/Manifest.h"

namespace iv::plugin {

TEST_CASE("Manifest: a full file gives each field") {
  const auto manifest = ManifestParser::parse(
      "id = \"aaos\"\nname = \"AAOS controls\"\napi = 1\n"
      "entry = \"main.lua\"\nfiles = [\"main.lua\", \"keys.lua\"]\n");
  REQUIRE(manifest.has_value());
  CHECK(manifest->id == "aaos");
  CHECK(manifest->name == "AAOS controls");
  CHECK(manifest->api == 1U);
  CHECK(manifest->entry == "main.lua");
  CHECK(manifest->files == std::vector<std::string>{"main.lua", "keys.lua"});
}

TEST_CASE("Manifest: name and entry have defaults") {
  const auto manifest = ManifestParser::parse("id = \"a-1\"\napi = 1\n");
  REQUIRE(manifest.has_value());
  CHECK(manifest->name == "a-1");
  CHECK(manifest->entry == "panel.lua");
  CHECK(manifest->files.empty());
}

TEST_CASE("Manifest: a missing or bad id is refused") {
  CHECK_FALSE(ManifestParser::parse("api = 1\n").has_value());
  CHECK_FALSE(ManifestParser::parse("id = \"\"\napi = 1\n").has_value());
  CHECK_FALSE(ManifestParser::parse("id = \"a b\"\napi = 1\n").has_value());
  CHECK_FALSE(ManifestParser::parse("id = \"a/b\"\napi = 1\n").has_value());
  CHECK_FALSE(ManifestParser::parse("id = 3\napi = 1\n").has_value());
  CHECK(ManifestParser::isValidId("Abc-12"));
  CHECK_FALSE(ManifestParser::isValidId("a_b"));
}

TEST_CASE("Manifest: the api is needed and must be a number from 1") {
  CHECK_FALSE(ManifestParser::parse("id = \"a\"\n").has_value());
  CHECK_FALSE(ManifestParser::parse("id = \"a\"\napi = 0\n").has_value());
  CHECK_FALSE(ManifestParser::parse("id = \"a\"\napi = \"1\"\n").has_value());
}

TEST_CASE("Manifest: a newer api reads, and is not supported") {
  const auto manifest = ManifestParser::parse("id = \"a\"\napi = 3\n");
  REQUIRE(manifest.has_value());
  CHECK(manifest->api == 3U);
  CHECK_FALSE(ManifestParser::isSupported(manifest->api));
  CHECK(ManifestParser::isSupported(1U));
  CHECK(ManifestParser::isSupported(2U));
  CHECK_FALSE(ManifestParser::isSupported(0U));
}

TEST_CASE("Manifest: an entry or a file must be a name in the folder") {
  CHECK_FALSE(
      ManifestParser::parse("id = \"a\"\napi = 1\nentry = \"../x.lua\"\n")
          .has_value());
  CHECK_FALSE(
      ManifestParser::parse("id = \"a\"\napi = 1\nentry = \"d/x.lua\"\n")
          .has_value());
  CHECK_FALSE(
      ManifestParser::parse("id = \"a\"\napi = 1\nfiles = [\"a\\\\b.lua\"]\n")
          .has_value());
  CHECK_FALSE(ManifestParser::parse("id = \"a\"\napi = 1\nfiles = \"x\"\n")
                  .has_value());
}

TEST_CASE("Manifest: text that is not TOML is refused with its line") {
  const auto manifest = ManifestParser::parse("id = \"a\"\napi = = 1\n");
  REQUIRE_FALSE(manifest.has_value());
  CHECK(manifest.error().message.find("line 2") != std::string::npos);
}

}  // namespace iv::plugin
