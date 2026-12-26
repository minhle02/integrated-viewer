// A real helper on the loop of the app: bytes go through cat and come back.
// The time of 8 MB is logged: a helper must move at least 20 Mbit/s.
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <thread>

#include "PluginTestSupport.h"
#include "iv/platform/ProgramLoop.h"
#include "iv/plugin/helper/HelperHub.h"
#include "iv/plugin/lua/LuaPlugin.h"

namespace iv::plugin {
namespace {

using std::chrono::steady_clock;

// 20 Mbit/s for 8 MB is 3.4 s: the test allows much more, for a busy machine,
// and logs the time.
constexpr size_t TOTAL = size_t{8} << 20U;
constexpr size_t PIECE = size_t{64} << 10U;
constexpr auto LONGEST = std::chrono::seconds(30);

std::string patternOf(const size_t i_size) {
  std::string bytes(i_size, '\0');
  for (size_t each = 0U; each < i_size; ++each) {
    bytes[each] = static_cast<char>('a' + (each % 26U));
  }
  return bytes;
}

}  // namespace

TEST_CASE("HelperProcess: 8 MB go through cat and come back in order") {
  auto loop = platform::ProgramLoop::make();
  REQUIRE(loop);
  HelperHub hub((*loop)->router(), [] {});
  const auto running = (*loop)->start();

  ProcessRequest request;
  request.program = "/bin/cat";
  const auto stream = hub.spawn(std::move(request));
  REQUIRE(stream);

  const std::string sent = patternOf(TOTAL);
  std::string came;
  came.reserve(TOTAL);
  size_t written = 0U;
  bool inputClosed = false;
  const auto start = steady_clock::now();
  while (stream->phase() != STREAM_PHASE_ENDED ||
         stream->waiting(STREAM_CHANNEL_STDOUT) > 0U) {
    REQUIRE(steady_clock::now() - start < LONGEST);
    bool moved = false;
    if (stream->phase() == STREAM_PHASE_OPEN && written < TOTAL &&
        stream->canWrite()) {
      const size_t size = std::min(PIECE, TOTAL - written);
      stream->write(std::string_view(sent).substr(written, size));
      written += size;
      moved = true;
    }
    if (written == TOTAL && !inputClosed) {
      stream->closeInput();
      inputClosed = true;
    }
    if (stream->waiting(STREAM_CHANNEL_STDOUT) > 0U) {
      came += stream->take(STREAM_CHANNEL_STDOUT, TOTAL);
      moved = true;
    }
    if (!moved) {
      std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
  }
  const auto took = std::chrono::duration_cast<std::chrono::milliseconds>(
      steady_clock::now() - start);
  const double seconds = std::chrono::duration<double>(took).count();
  WARN("8 MB through cat in "
       << took.count() << " ms: "
       << static_cast<double>(TOTAL) * 8.0 / 1.0e6 / std::max(seconds, 0.001)
       << " Mbit/s");
  CHECK(stream->error() == STREAM_ERROR_NONE);
  CHECK(stream->exitCode() == 0);
  CHECK(came.size() == TOTAL);
  const bool same = came == sent;  // not printed: 8 MB
  CHECK(same);
}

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
