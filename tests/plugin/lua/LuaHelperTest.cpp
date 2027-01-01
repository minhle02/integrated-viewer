// The global helper: helper.spawnProcess on desktop, the helper object, the
// error lines in the log, and require("flatbuffers").
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "LuaTestSupport.h"
#include "iv/base/ByteSource.h"
#include "iv/plugin/core/Asset.h"
#include "iv/plugin/core/Helpers.h"

// The shell of a .sh asset: none is at a fixed place on Windows.
#if defined(_WIN32)
#define IV_SYSTEM_SHELL ""
#else
#define IV_SYSTEM_SHELL "/bin/sh"
#endif

namespace iv::plugin {

using test::Calls;
using test::has;

namespace {

// Gives fake streams, and keeps what the plugin asked for.
class FakeProcessHelpers final : public ProcessHelpers {
 public:
  std::shared_ptr<DeviceStream> spawn(ProcessRequest i_request) override {
    requests.push_back(std::move(i_request));
    if (full) {
      return nullptr;
    }
    streams.push_back(std::make_shared<FakeStream>());
    return streams.back();
  }

  bool full = false;
  std::vector<ProcessRequest> requests;
  std::vector<std::shared_ptr<FakeStream>> streams;
};

struct HelperRig {
  test::Loaded loaded;
  FakeProcessHelpers processes;
  PluginHelpers helpers;

  void tick() { loaded.tick(); }
  Calls& calls() { return loaded.device.calls; }
  FakeStream& stream(const size_t i_index = 0U) {
    REQUIRE(processes.streams.size() > i_index);
    return *processes.streams[i_index];
  }
  bool logged(const std::string& i_part) const {
    for (const PluginLogLine& line : loaded.plugin->log().lines()) {
      if (has(line.text, i_part)) {
        return true;
      }
    }
    return false;
  }
};

// Loads panel.lua with the asset bin/run.sh, and the helpers unless
// i_noHelpers.
std::unique_ptr<HelperRig> load(const std::string& i_script,
                                const bool i_noHelpers = false) {
  auto rig = std::make_unique<HelperRig>();
  rig->helpers.processes = &rig->processes;
  test::Loaded& loaded = rig->loaded;
  loaded.folder.write("panel.lua", i_script);
  loaded.folder.write("bin/run.sh", "echo run\n");
  Limits limits;
  limits.clock = loaded.clock.function();
  Manifest manifest;
  manifest.name = "helpers";
  manifest.title = "Helpers";
  manifest.entryPoint = "panel.lua";
  manifest.files = {"panel.lua"};
  manifest.assets = {"bin/run.sh", "bin/gone"};
  loaded.plugin =
      LuaPlugin::load(manifest, loaded.folder.path(), limits,
                      {.index = 0U,
                       .scenes = {&loaded.scene, &loaded.secondScene},
                       .assets = nullptr,
                       .channels = &loaded.device.channels(),
                       .options = &loaded.options,
                       .helpers = i_noHelpers ? nullptr : &rig->helpers});
  return rig;
}

}  // namespace

TEST_CASE("Helpers: the global has the call of the platform") {
  const auto rig = load(R"(
    assert(type(helper) == "table")
    if system.platform == "web" then
      assert(helper.spawnProcess == nil)
    else
      assert(type(helper.spawnProcess) == "function")
    end
  )");
  CHECK(rig->loaded.error().empty());
}

TEST_CASE("Helpers: require gives the FlatBuffers runtime") {
  const auto rig = load(R"(
    local fb = require("flatbuffers")
    local b = fb.Builder(0)
    local s = b:CreateString("hello")
    b:Finish(s)
    local bytes = b:Output()
    assert(#bytes > 8, "short: " .. #bytes)
    assert(bytes:find("hello", 1, true))
    assert(require("flatbuffers.numTypes") == fb.N)
  )");
  CHECK(rig->loaded.error().empty());
}

#if !defined(__EMSCRIPTEN__)

TEST_CASE("Helpers: a script asset starts through the shell, in the folder") {
  const auto rig = load(R"(
    task.spawn(function()
      local h = helper.spawnProcess("bin/run.sh", { "a", "b" },
                                    { cwd = "work", env = { B = "2", A = "1" } })
      adbDeviceChannel.shell("running " .. tostring(h:running()))
    end)
  )");
  rig->tick();
  REQUIRE(rig->processes.requests.size() == 1U);
  const ProcessRequest& request = rig->processes.requests[0];
  const std::filesystem::path folder = rig->loaded.folder.path();
  if (std::string_view(IV_SYSTEM_SHELL).empty()) {
    CHECK(request.program.stem() == "sh");  // the sh.exe found on PATH
  } else {
    CHECK(request.program == IV_SYSTEM_SHELL);
  }
  CHECK(request.args ==
        std::vector<std::string>{(folder / "bin/run.sh").string(), "a", "b"});
  CHECK(request.folder == folder / "work");
  CHECK(request.environment == std::vector<std::pair<std::string, std::string>>{
                                   {"A", "1"}, {"B", "2"}});
  CHECK(rig->calls().empty());  // it waits for the open
  rig->stream().open();
  rig->tick();
  CHECK(rig->calls() == Calls{"shell running true"});
}

TEST_CASE("Helpers: a name is found on PATH, and the folder is the plugin's") {
  const auto rig = load(R"(
    task.spawn(function() helper.spawnProcess("sh") end)
  )");
  rig->tick();
  REQUIRE(rig->processes.requests.size() == 1U);
  const ProcessRequest& request = rig->processes.requests[0];
  CHECK(request.program.stem() == "sh");  // sh.EXE on Windows
  CHECK(request.args.empty());
  CHECK(request.folder == rig->loaded.folder.path());
}

TEST_CASE(
    "Helpers: readExactly joins the pieces, then write, closeInput, wait") {
  const auto rig = load(R"(
    task.spawn(function()
      local h = helper.spawnProcess("sh")
      h:write("ping")
      adbDeviceChannel.shell("head " .. h:readExactly(4))
      adbDeviceChannel.shell("body " .. h:readExactly(6))
      h:closeInput()
      adbDeviceChannel.shell("code " .. h:wait())
      adbDeviceChannel.shell("running " .. tostring(h:running()))
    end)
  )");
  rig->tick();
  FakeStream& stream = rig->stream();
  stream.open();
  rig->tick();
  CHECK(stream.written == "ping");
  stream.give(STREAM_CHANNEL_STDOUT, "ab");
  rig->tick();
  CHECK(rig->calls().empty());
  stream.give(STREAM_CHANNEL_STDOUT, "cdefg");
  rig->tick();
  CHECK(rig->calls() == Calls{"shell head abcd"});
  stream.give(STREAM_CHANNEL_STDOUT, "hijk");
  rig->tick();
  CHECK(rig->calls().back() == "shell body efghij");
  CHECK(stream.inputClosed);
  stream.exit(0);
  stream.end();
  rig->tick();
  CHECK(rig->loaded.error().empty());
  CHECK(rig->calls() == Calls{"shell head abcd", "shell body efghij",
                              "shell code 0", "shell running false"});
}

TEST_CASE("Helpers: readExactly gives nil when the helper ends first") {
  const auto rig = load(R"(
    task.spawn(function()
      local h = helper.spawnProcess("sh")
      adbDeviceChannel.shell("got " .. tostring(h:readExactly(10)))
      adbDeviceChannel.shell("rest " .. h:read())
    end)
  )");
  rig->tick();
  rig->stream().open();
  rig->stream().give(STREAM_CHANNEL_STDOUT, "short");
  rig->tick();
  rig->stream().end();
  rig->tick();
  CHECK(rig->calls() == Calls{"shell got nil", "shell rest short"});
}

TEST_CASE("Helpers: the error lines go to the plugin log, not to the output") {
  const auto rig = load(R"(
    task.spawn(function()
      local h = helper.spawnProcess("sh")
      adbDeviceChannel.shell("out " .. h:readLine())
    end)
  )");
  rig->tick();
  FakeStream& stream = rig->stream();
  stream.open();
  stream.give(STREAM_CHANNEL_STDERR, "warn one\npart");
  stream.give(STREAM_CHANNEL_STDOUT, "line\n");
  rig->tick();
  CHECK(rig->calls() == Calls{"shell out line"});
  CHECK(rig->logged("helper: warn one"));
  CHECK_FALSE(rig->logged("part"));
  stream.end();
  rig->tick();
  CHECK(rig->logged("helper: part"));
}

TEST_CASE("Helpers: the error output that waits goes to the log at the close") {
  const auto rig = load(R"(
    task.spawn(function()
      local h <close> = helper.spawnProcess("sh")
      h:wait()
    end)
  )");
  rig->tick();
  FakeStream& stream = rig->stream();
  stream.open();
  rig->tick();
  // The end and the last errors come in the same frame, before the task runs.
  stream.give(STREAM_CHANNEL_STDERR, "first\nlast words");
  stream.exit(1);
  stream.end();
  rig->tick();
  CHECK(stream.closed);
  CHECK(rig->logged("helper: first"));
  CHECK(rig->logged("helper: last words"));
}

TEST_CASE("Helpers: a helper that is the engine of a log goes to the app") {
  struct FakeSources final : LogSources {
    std::vector<LogSourceSpec> added;
    std::expected<uint64_t, std::string> add(LogSourceSpec i_spec) override {
      added.push_back(std::move(i_spec));
      return added.size();
    }
    std::expected<void, std::string> open(uint64_t /*i_source*/) override {
      return {};
    }
    void remove(uint64_t /*i_source*/) override { added.clear(); }
    void report(const LogSaveReport& /*i_report*/) override {}
  } sources;
  const auto rig = load(R"(
    task.spawn(function()
      local h <close> = helper.spawnProcess("python3")
      logcat.addSource{ title = "T", files = { "a" }, engine = h }
      task.sleep(0)
      h:write("no longer its own")
    end)
  )");
  rig->loaded.device.channels().sources = &sources;
  rig->tick();
  const auto stream = rig->processes.streams.at(0U);
  stream->open();
  stream->give(STREAM_CHANNEL_STDERR, "before\n");
  rig->tick();
  REQUIRE(sources.added.size() == 1U);
  CHECK(sources.added[0].engine == stream);
  CHECK(rig->logged("helper: before"));
  sources.added[0].log("after");
  CHECK(rig->logged("helper: after"));
  // The helper is the app's now. A mistake ends the plugin, and the source.
  rig->tick();
  CHECK_FALSE(rig->loaded.error().empty());
  CHECK(sources.added.empty());
  CHECK(stream->written.empty());
}

TEST_CASE("Helpers: the reasons of a spawn that gives no helper") {
  const auto rig = load(R"(
    task.spawn(function()
      local h, why, message = helper.spawnProcess("bin/gone")
      adbDeviceChannel.shell(why .. ": " .. message)
      h, why = helper.spawnProcess("no/asset")
      adbDeviceChannel.shell(why)
      h, why = helper.spawnProcess("iv-no-such-program")
      adbDeviceChannel.shell(why)
      h, why, message = helper.spawnProcess("sh")
      adbDeviceChannel.shell(why .. ": " .. message)
    end)
  )");
  rig->tick();
  REQUIRE(rig->calls().size() == 3U);
  CHECK(has(rig->calls()[0], "shell not found: the asset bin/gone"));
  CHECK(rig->calls()[1] == "shell not found");
  CHECK(rig->calls()[2] == "shell not found");
  rig->stream().end(STREAM_ERROR_FAILED, "no such file");
  rig->tick();
  CHECK(rig->calls().back() == "shell failed: no such file");
}

TEST_CASE(
    "Helpers: 4 helpers of a plugin run at once, and the app may refuse") {
  const auto rig = load(R"(
    task.spawn(function()
      local all = {}
      for i = 1, 4 do all[i] = helper.spawnProcess("sh") end
      local h, why, message = helper.spawnProcess("sh")
      adbDeviceChannel.shell(why .. ": " .. message)
      all[1]:kill()
      h, why = helper.spawnProcess("sh")
      adbDeviceChannel.shell(why)
    end)
  )");
  for (size_t each = 0U; each < 4U; ++each) {
    rig->tick();
    rig->stream(each).open();
  }
  rig->processes.full = true;
  rig->tick();
  REQUIRE(rig->calls().size() == 2U);
  CHECK(rig->calls()[0] == "shell busy: 4 helpers of this plugin run");
  CHECK(rig->stream(0U).closed);
  CHECK(rig->calls()[1] == "shell busy");  // the app's 16 run
}

TEST_CASE("Helpers: no helpers in the window gives failed") {
  const auto rig = load(R"(
    task.spawn(function()
      local h, why = helper.spawnProcess("sh")
      adbDeviceChannel.shell(why)
    end)
  )",
                        true);
  rig->tick();
  CHECK(rig->calls() == Calls{"shell failed"});
}

TEST_CASE("Helpers: <close> and the stop of the plugin end the helpers") {
  const auto rig = load(R"(
    task.spawn(function()
      do
        local h <close> = helper.spawnProcess("sh")
      end
      local kept = helper.spawnProcess("sh")
      task.sleep(1000)
    end)
  )");
  rig->tick();
  rig->stream(0U).open();
  rig->tick();
  CHECK(rig->stream(0U).closed);
  rig->stream(1U).open();
  rig->tick();
  CHECK_FALSE(rig->stream(1U).closed);
  rig->loaded.plugin->stop();
  CHECK(rig->stream(1U).closed);
}

TEST_CASE("Helpers: a spawn needs a task, and checks its arguments") {
  CHECK(has(load("helper.spawnProcess('sh')")->loaded.error(),
            "can wait only in a task"));
  const auto rig = load(R"(
    task.spawn(function() helper.spawnProcess("sh", { 1 }) end)
  )");
  rig->tick();
  CHECK(has(rig->loaded.error(), "args[1] must be a string"));
}

#else

namespace {

// Gives fake streams, and keeps what the plugin asked for.
class FakeWorkerHelpers final : public WorkerHelpers {
 public:
  std::shared_ptr<DeviceStream> spawn(WorkerRequest i_request) override {
    requests.push_back(std::move(i_request));
    streams.push_back(std::make_shared<FakeStream>());
    return streams.back();
  }

  std::vector<WorkerRequest> requests;
  std::vector<std::shared_ptr<FakeStream>> streams;
};

// The script bin/echo.js, at once; any other asset is not found.
class ScriptAssets final : public AssetSource {
 public:
  std::shared_ptr<AssetJob> open(const std::filesystem::path& /*i_folder*/,
                                 const std::string& i_path) override {
    if (i_path != "bin/echo.js") {
      return std::make_shared<DoneAsset>(ASSET_STATUS_NOT_FOUND);
    }
    return std::make_shared<DoneAsset>(
        base::MemorySource::ofText("onmessage = () => {};"));
  }
};

struct WorkerRig {
  test::Loaded loaded;
  ScriptAssets assets;
  FakeWorkerHelpers workers;
  PluginHelpers helpers;
};

std::unique_ptr<WorkerRig> loadWorker(const std::string& i_script) {
  auto rig = std::make_unique<WorkerRig>();
  rig->helpers.workers = &rig->workers;
  test::Loaded& loaded = rig->loaded;
  loaded.folder.write("panel.lua", i_script);
  Limits limits;
  limits.clock = loaded.clock.function();
  Manifest manifest;
  manifest.name = "workers";
  manifest.title = "Workers";
  manifest.entryPoint = "panel.lua";
  manifest.files = {"panel.lua"};
  manifest.assets = {"bin/echo.js", "bin/gone.js", "data.bin"};
  loaded.plugin =
      LuaPlugin::load(manifest, loaded.folder.path(), limits,
                      {.index = 0U,
                       .scenes = {&loaded.scene, &loaded.secondScene},
                       .assets = &rig->assets,
                       .channels = &loaded.device.channels(),
                       .options = &loaded.options,
                       .helpers = &rig->helpers});
  return rig;
}

}  // namespace

TEST_CASE("Helpers: spawnWorker starts the script's bytes, with its args") {
  const auto rig = loadWorker(R"(
    task.spawn(function()
      local h = helper.spawnWorker("bin/echo.js", { "one", "two" })
      h:write("ping")
      adbDeviceChannel.shell("got " .. h:readExactly(4))
      h:closeInput()
      adbDeviceChannel.shell("code " .. h:wait())
    end)
  )");
  rig->loaded.tick();
  REQUIRE(rig->workers.requests.size() == 1U);
  const WorkerRequest& request = rig->workers.requests[0];
  CHECK(request.script == "bin/echo.js");
  CHECK(request.bytes == "onmessage = () => {};");
  CHECK(request.args == std::vector<std::string>{"one", "two"});
  CHECK(request.folder == rig->loaded.folder.path().generic_string());
  CHECK(request.assets.size() == 3U);
  FakeStream& stream = *rig->workers.streams[0];
  stream.open();
  rig->loaded.tick();
  CHECK(stream.written == "ping");
  stream.give(STREAM_CHANNEL_STDOUT, "PING");
  rig->loaded.tick();
  CHECK(stream.inputClosed);
  stream.exit(0);
  stream.end();
  rig->loaded.tick();
  CHECK(rig->loaded.error().empty());
  CHECK(rig->loaded.device.calls == Calls{"shell got PING", "shell code 0"});
}

TEST_CASE("Helpers: spawnWorker takes a .js asset, and gives the reasons") {
  const auto rig = loadWorker(R"(
    task.spawn(function()
      local h, why, message = helper.spawnWorker("bin/gone.js")
      adbDeviceChannel.shell(why .. ": " .. message)
      helper.spawnWorker("data.bin")
    end)
  )");
  rig->loaded.tick();
  CHECK(rig->loaded.device.calls ==
        Calls{"shell not found: the script is not in the plugin"});
  CHECK(has(rig->loaded.error(), "is not a .js file in the assets"));
}

#endif

}  // namespace iv::plugin
