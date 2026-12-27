// Where helper.spawnProcess finds a program: a full path, an asset, then PATH.
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "PluginTestSupport.h"
#include "iv/plugin/core/ProgramSearch.h"
#include "support/Required.h"

namespace iv::plugin {
namespace {

bool has(const std::string& i_text, const std::string& i_part) {
  return i_text.find(i_part) != std::string::npos;
}

}  // namespace

TEST_CASE("ProgramSearch: a full path is used, or not found") {
  const TempFolder folder;
  folder.write("tool", "x");
  const std::vector<std::string> assets;
  ProgramPlaces places;
  places.folder = folder.path();
  places.assets = assets;
  std::string looked;
  const std::string full = (folder.path() / "tool").string();
  CHECK(ProgramSearch::find(full, places, &looked) == folder.path() / "tool");
  const std::string missing = (folder.path() / "none").string();
  CHECK_FALSE(ProgramSearch::find(missing, places, &looked));
  CHECK(has(looked, "full path"));
}

TEST_CASE("ProgramSearch: an asset path is in the plugin's folder") {
  const TempFolder folder;
  folder.write("bin/run.sh", "echo");
  const std::vector<std::string> assets{"bin/run.sh", "bin/gone"};
  ProgramPlaces places;
  places.folder = folder.path();
  places.assets = assets;
  std::string looked;
  CHECK(ProgramSearch::find("bin/run.sh", places, &looked) ==
        folder.path() / "bin/run.sh");
  CHECK_FALSE(ProgramSearch::find("bin/gone", places, &looked));
  CHECK(has(looked, "asset bin/gone"));
  // A path that is not an asset is not looked for on PATH.
  CHECK_FALSE(ProgramSearch::find("bin/other", places, &looked));
  CHECK(has(looked, "not looked for on PATH"));
}

TEST_CASE(
    "ProgramSearch: a name is looked for in each folder of PATH, in order") {
  const TempFolder first;
  const TempFolder second;
  second.write("tool", "x");
  second.write("other.CMD", "x");
  const std::vector<std::string> assets;
  ProgramPlaces places;
  places.assets = assets;
  places.path = first.path().string() + ";;" + second.path().string();
  places.pathExtensions = ".EXE;.CMD";
  places.separator = ';';
  std::string looked;
  CHECK(ProgramSearch::find("tool", places, &looked) == second.path() / "tool");
  CHECK(ProgramSearch::find("other", places, &looked) ==
        second.path() / "other.CMD");
  CHECK_FALSE(ProgramSearch::find("none", places, &looked));
  CHECK(has(looked, "2 folders of PATH"));
}

TEST_CASE("ProgramSearch: a script starts through its interpreter") {
  const std::filesystem::path shell = "/bin/sh";
  const std::filesystem::path powerShell = "/ps/powershell.exe";
  const auto scriptFound =
      ProgramSearch::starter("/p/run.sh", shell, std::nullopt);
  REQUIRE(scriptFound.has_value());
  const FoundProgram& script = testsupport::Required::of(scriptFound);
  CHECK(script.program == shell);
  CHECK(script.words == std::vector<std::string>{"/p/run.sh"});
  CHECK_FALSE(ProgramSearch::starter("/p/run.ps1", shell, std::nullopt));
  CHECK_FALSE(ProgramSearch::starter("/p/run.sh", std::nullopt, powerShell));
  const auto powerFound =
      ProgramSearch::starter("/p/run.ps1", shell, powerShell);
  REQUIRE(powerFound.has_value());
  const FoundProgram& power = testsupport::Required::of(powerFound);
  CHECK(power.program == powerShell);
  CHECK(power.words.back() == "/p/run.ps1");
  CHECK(power.words.front() == "-NoProfile");
  const auto plainFound =
      ProgramSearch::starter("/p/tool", shell, std::nullopt);
  REQUIRE(plainFound.has_value());
  const FoundProgram& plain = testsupport::Required::of(plainFound);
  CHECK(plain.program == "/p/tool");
  CHECK(plain.words.empty());
}

}  // namespace iv::plugin
