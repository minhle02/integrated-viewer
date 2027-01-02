// system.openUrl and dialog.chooseSaveFile, with a system that the test plays.
#include <catch2/catch_test_macros.hpp>
#include <expected>
#include <memory>
#include <string>
#include <vector>

#include "LuaTestSupport.h"

namespace iv::plugin {
namespace {

using test::has;
using test::Loaded;
using Lines = std::vector<std::string>;

struct FakeSystem final : SystemAccess {
  Lines calls;
  std::shared_ptr<FileJob> job = std::make_shared<FileJob>();
  std::string refusal;  // of openUrl, if it is not empty

  std::shared_ptr<FileJob> chooseSaveFile(const std::string& i_name) override {
    calls.push_back("choose " + i_name);
    return job;
  }
  std::expected<void, std::string> openUrl(const std::string& i_url) override {
    calls.push_back("open " + i_url);
    if (!refusal.empty()) {
      return std::unexpected(refusal);
    }
    return {};
  }
};

std::string started(const std::string& i_body) {
  return "plugin.onStart(function()\n" + i_body + "\nend)\n";
}

std::string lastLine(const Loaded& i_loaded) {
  return i_loaded.plugin->log().lines().back().text;
}

}  // namespace

TEST_CASE("Lua system: openUrl gives true, or the reason") {
  const auto loaded =
      test::load(started("print(system.openUrl('https://a.b/c'))"));
  FakeSystem system;
  loaded->device.channels().system = &system;
  SECTION("it opens") {
    loaded->tick(false);
    CHECK(lastLine(*loaded) == "true");
  }
  SECTION("it is refused") {
    system.refusal = "blocked";
    loaded->tick(false);
    CHECK(lastLine(*loaded) == "nil\tblocked");
  }
  CHECK(system.calls == Lines{"open https://a.b/c"});
  CHECK(loaded->error().empty());
}

TEST_CASE("Lua system: chooseSaveFile waits for the user") {
  const auto loaded =
      test::load(started("print(dialog.chooseSaveFile('a.log'))"));
  FakeSystem system;
  loaded->device.channels().system = &system;
  loaded->tick(false);
  CHECK(system.calls == Lines{"choose a.log"});
  CHECK(has(lastLine(*loaded), "loaded"));
  SECTION("a path") { system.job->text = "/picked/a.log"; }
  SECTION("given up") { system.job->error = "cancelled"; }
  system.job->done = true;
  loaded->tick(false);
  CHECK(lastLine(*loaded) ==
        (system.job->error.empty() ? "/picked/a.log" : "nil\tcancelled"));
}

TEST_CASE("Lua system: a mistake, and no system") {
  CHECK(has(test::load("system.openUrl('https://a')")->error(),
            "only in a task"));
  CHECK(
      has(test::load("dialog.chooseSaveFile('a')")->error(), "only in a task"));
  const auto wrong = test::load(started("system.openUrl(1)"));
  wrong->tick(false);
  CHECK(has(wrong->error(), "the URL must be a string"));
  const auto alone = test::load(
      started("print(system.openUrl('https://a'), dialog.pickFile and 1)\n"
              "print(dialog.chooseSaveFile('a'))"));
  alone->tick(false);
  CHECK(alone->error().empty());
  CHECK(lastLine(*alone) == "nil\tno dialog");
}

}  // namespace iv::plugin
