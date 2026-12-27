// The packs of the plugins: a zip that is unpacked into a folder of the cache,
// once for each change, and refused when a path would leave its folder.
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "PluginTestSupport.h"
#include "ZipOf.h"
#include "iv/plugin/host/PackUnpacker.h"

namespace iv::plugin {
namespace {

using test::zipOf;

std::string textOf(const std::filesystem::path& i_file) {
  std::ifstream stream(i_file, std::ios::binary);
  return {std::istreambuf_iterator<char>(stream),
          std::istreambuf_iterator<char>()};
}

const test::ZipFiles& labFiles() {
  static const test::ZipFiles files{
      {"plugin.toml", "name = \"lab\"\nentry_point = \"main.lua\"\n"},
      {"main.lua", "print('hi')\n"},
      {"bin/", ""},
      {"bin/run.sh", "echo run\n"}};
  return files;
}

// Changes each byte of a text in the zip: the same length, in each header.
std::string replaced(std::string i_zip, const std::string& i_from,
                     const std::string& i_to) {
  REQUIRE(i_from.size() == i_to.size());
  size_t at = 0U;
  while ((at = i_zip.find(i_from, at)) != std::string::npos) {
    i_zip.replace(at, i_from.size(), i_to);
    at += i_to.size();
  }
  return i_zip;
}

// Gives each file of the zip a mode, as a zip tool of a POSIX system does.
std::string withMode(std::string i_zip, const uint32_t i_mode) {
  constexpr std::string_view CENTRAL = "PK\x01\x02";
  constexpr size_t ATTRIBUTES = 38U;
  const uint32_t value = i_mode << 16U;
  size_t at = 0U;
  while ((at = i_zip.find(CENTRAL, at)) != std::string::npos) {
    for (size_t byte = 0U; byte < 4U; ++byte) {
      i_zip[at + ATTRIBUTES + byte] =
          static_cast<char>((value >> (8U * byte)) & 0xFFU);
    }
    at += CENTRAL.size();
  }
  return i_zip;
}

#if !defined(_WIN32)
bool runs(const std::filesystem::path& i_file) {
  return (std::filesystem::status(i_file).permissions() &
          std::filesystem::perms::owner_exec) != std::filesystem::perms::none;
}
#endif

}  // namespace

TEST_CASE("PackUnpacker: a pack is unpacked into a folder of the cache") {
  const TempFolder root;
  root.write("lab.ivplugin", zipOf(labFiles()));
  const auto folder =
      PackUnpacker::unpack(root.path() / "lab.ivplugin", root.path() / "cache");
  REQUIRE(folder.has_value());
  const std::filesystem::path& unpacked = folder.value();
  CHECK(unpacked.parent_path() == root.path() / "cache");
  CHECK(unpacked.filename().string().starts_with("lab-"));
  CHECK(textOf(unpacked / "main.lua") == "print('hi')\n");
  CHECK(textOf(unpacked / "bin/run.sh") == "echo run\n");
  CHECK_FALSE(std::filesystem::exists(
      root.path() / "cache" / (unpacked.filename().string() + ".partial")));
}

TEST_CASE("PackUnpacker: the same pack is not unpacked again; a new one is") {
  const TempFolder root;
  const std::filesystem::path pack = root.path() / "lab.ivplugin";
  root.write("lab.ivplugin", zipOf(labFiles()));
  const auto first = PackUnpacker::unpack(pack, root.path() / "cache");
  REQUIRE(first.has_value());
  const std::filesystem::path& folder = first.value();
  // A mark that a new unpack would take away.
  std::ofstream(folder / "main.lua", std::ios::binary) << "changed";
  CHECK(PackUnpacker::unpack(pack, root.path() / "cache").value() == folder);
  CHECK(textOf(folder / "main.lua") == "changed");

  test::ZipFiles files = labFiles();
  files[1].second = "print('new')\n";
  root.write("lab.ivplugin", zipOf(files));
  std::filesystem::last_write_time(
      pack, std::filesystem::last_write_time(pack) + std::chrono::seconds(5));
  CHECK(PackUnpacker::unpack(pack, root.path() / "cache").value() == folder);
  CHECK(textOf(folder / "main.lua") == "print('new')\n");
}

TEST_CASE("PackUnpacker: two packs of one name in two folders stay apart") {
  const TempFolder root;
  root.write("a/lab.ivplugin", zipOf(labFiles()));
  root.write("b/lab.ivplugin", zipOf(labFiles()));
  const auto one =
      PackUnpacker::unpack(root.path() / "a/lab.ivplugin", root.path() / "c");
  const auto two =
      PackUnpacker::unpack(root.path() / "b/lab.ivplugin", root.path() / "c");
  REQUIRE(one.has_value());
  REQUIRE(two.has_value());
  CHECK(one.value() != two.value());
}

TEST_CASE("PackUnpacker: a path that leaves the folder refuses the pack") {
  const TempFolder root;
  test::ZipFiles files = labFiles();
  files.emplace_back("bin/../../evil.lua", "x");
  root.write("up.ivplugin", zipOf(files));
  const auto up =
      PackUnpacker::unpack(root.path() / "up.ivplugin", root.path() / "cache");
  REQUIRE_FALSE(up.has_value());
  CHECK(up.error().message.find("leaves its folder") != std::string::npos);
  CHECK_FALSE(std::filesystem::exists(root.path() / "evil.lua"));

  // A full path: the writer refuses one, so the name is changed after.
  files = labFiles();
  files.emplace_back("Zetc/evil.lua", "x");
  root.write("full.ivplugin",
             replaced(zipOf(files), "Zetc/evil.lua", "/etc/evil.lua"));
  CHECK_FALSE(
      PackUnpacker::unpack(root.path() / "full.ivplugin", root.path() / "cache")
          .has_value());

  files = labFiles();
  files.emplace_back("Z:\\evil.lua", "x");
  root.write("drive.ivplugin", zipOf(files));
  CHECK_FALSE(PackUnpacker::unpack(root.path() / "drive.ivplugin",
                                   root.path() / "cache")
                  .has_value());
}

#if !defined(_WIN32)
TEST_CASE("PackUnpacker: a file that runs in the zip runs after the unpack") {
  const TempFolder root;
  root.write("run.ivplugin", withMode(zipOf(labFiles()), 0100755U));
  root.write("data.ivplugin", withMode(zipOf(labFiles()), 0100644U));
  const auto run =
      PackUnpacker::unpack(root.path() / "run.ivplugin", root.path() / "cache");
  const auto data = PackUnpacker::unpack(root.path() / "data.ivplugin",
                                         root.path() / "cache");
  REQUIRE(run.has_value());
  REQUIRE(data.has_value());
  CHECK(runs(run.value() / "bin/run.sh"));
  CHECK_FALSE(runs(data.value() / "bin/run.sh"));
}
#endif

TEST_CASE("PackUnpacker: a link refuses the pack") {
  const TempFolder root;
  root.write("link.ivplugin", withMode(zipOf(labFiles()), 0120777U));
  const auto link = PackUnpacker::unpack(root.path() / "link.ivplugin",
                                         root.path() / "cache");
  REQUIRE_FALSE(link.has_value());
  CHECK(link.error().message.find("link") != std::string::npos);
}

TEST_CASE("PackUnpacker: a pack needs plugin.toml at its top, and its limits") {
  const TempFolder root;
  root.write("deep.ivplugin", zipOf({{"lab/plugin.toml", "name = \"lab\""},
                                     {"lab/main.lua", ""}}));
  const auto deep = PackUnpacker::unpack(root.path() / "deep.ivplugin",
                                         root.path() / "cache");
  REQUIRE_FALSE(deep.has_value());
  CHECK(deep.error().message == "the pack has no plugin.toml at its top");

  root.write("lab.ivplugin", zipOf(labFiles()));
  CHECK_FALSE(PackUnpacker::unpack(root.path() / "lab.ivplugin",
                                   root.path() / "cache",
                                   {.mostBytes = 10U, .mostFiles = 100U})
                  .has_value());
  CHECK_FALSE(PackUnpacker::unpack(root.path() / "lab.ivplugin",
                                   root.path() / "cache",
                                   {.mostBytes = 1000U, .mostFiles = 2U})
                  .has_value());

  root.write("text.ivplugin", "not a zip");
  CHECK_FALSE(
      PackUnpacker::unpack(root.path() / "text.ivplugin", root.path() / "cache")
          .has_value());
}

}  // namespace iv::plugin
