// A plugin that talks to a real helper: Lua, the hub and the loop of the app.
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <string>
#include <thread>

#include "PluginTestSupport.h"
#include "iv/platform/ProgramLoop.h"
#include "iv/plugin/helper/HelperHub.h"
#include "iv/plugin/lua/LuaPlugin.h"

namespace iv::plugin {
namespace {

using std::chrono::steady_clock;

constexpr auto LONGEST = std::chrono::seconds(30);

}  // namespace

TEST_CASE("HelperProcess: a plugin talks to sh through the hub") {
  auto loop = platform::ProgramLoop::make();
  REQUIRE(loop);
  HelperHub hub((*loop)->router(), [] {});
  const auto running = (*loop)->start();
  PluginHelpers helpers;
  helpers.processes = &hub;

  const TempFolder folder;
  folder.write("main.lua", R"(
    task.spawn(function()
      local h <close>, why, message = helper.spawnProcess("sh",
        { "-c", "read x; echo \"got $x in $(basename \"$PWD\") $NAME\"; echo bad >&2; exit 4" },
        { env = { NAME = "named" } })
      assert(h, tostring(why) .. " " .. tostring(message))
      h:write("hi\n")
      print(h:readLine())
      print("code " .. h:wait())
    end)
  )");
  Manifest manifest;
  manifest.name = "run";
  manifest.title = "Run";
  manifest.entryPoint = "main.lua";
  manifest.files = {"main.lua"};
  const auto plugin = LuaPlugin::load(manifest, folder.path(), Limits{},
                                      {.index = 0U,
                                       .scenes = {},
                                       .assets = nullptr,
                                       .channels = nullptr,
                                       .options = nullptr,
                                       .helpers = &helpers});
  REQUIRE_FALSE(plugin->error().has_value());
  const auto logged = [&plugin](const std::string& i_text) {
    for (const PluginLogLine& line : plugin->log().lines()) {
      if (line.text == i_text) {
        return true;
      }
    }
    return false;
  };
  const auto start = steady_clock::now();
  const auto allLines = [&plugin] {
    std::string text;
    for (const PluginLogLine& line : plugin->log().lines()) {
      text += line.text + "\n";
    }
    return text;
  };
  while (!logged("code 4") || !logged("helper: bad")) {
    INFO("the log:\n" << allLines());
    REQUIRE(steady_clock::now() - start < LONGEST);
    REQUIRE_FALSE(plugin->error().has_value());
    plugin->tick(steady_clock::now() + std::chrono::milliseconds(4));
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  CHECK(logged("got hi in " + folder.path().filename().string() + " named"));
}

}  // namespace iv::plugin
