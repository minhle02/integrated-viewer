// The example plugin remote-logs, with helpers, files and a viewer that the
// test plays. Its helpers have tests of their own: remoteLogsWorker.spec.ts
// and test_remote_logs.py.
#include <catch2/catch_test_macros.hpp>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "LuaTestSupport.h"
#include "iv/plugin/core/Helpers.h"
#include "iv/plugin/core/LogSources.h"
#include "iv/plugin/core/SystemAccess.h"
#include "iv/plugin/core/TempFiles.h"

// On the web the same script starts a Worker.
#if !defined(__EMSCRIPTEN__)

namespace iv::plugin {
namespace {

using Lines = std::vector<std::string>;

// What the plugin reaches. Each call is written down, and succeeds.
struct FakeApp final : ProcessHelpers, TempFiles, LogSources, SystemAccess {
  Lines calls;
  std::vector<std::shared_ptr<FakeStream>> helpers;
  std::vector<LogSourceSpec> added;
  uint64_t endedSave = 0U;
  std::string saveAsError;
  std::string openError;

  std::shared_ptr<DeviceStream> spawn(ProcessRequest i_request) override {
    std::string call = "spawn";
    // Without the path of the script.
    for (size_t at = 1U; at < i_request.args.size(); ++at) {
      call += " " + i_request.args[at];
    }
    calls.push_back(std::move(call));
    helpers.push_back(std::make_shared<FakeStream>());
    helpers.back()->open();
    return helpers.back();
  }

  std::shared_ptr<FileJob> ended(std::string i_call, std::string i_text,
                                 std::string i_error = {}) {
    calls.push_back(std::move(i_call));
    return std::make_shared<FileJob>(FileJob{
        .done = true, .text = std::move(i_text), .error = std::move(i_error)});
  }
  std::shared_ptr<FileJob> create(const TempFileRequest& i_request) override {
    return ended("create " + i_request.name, "temp1");
  }
  std::shared_ptr<FileJob> remove(const TempFileRef& i_file) override {
    return ended("remove file " + i_file.path, "");
  }
  std::shared_ptr<FileJob> saveAs(const TempFileSave& i_save) override {
    return ended("saveAs " + i_save.paths.at(0U), i_save.name, saveAsError);
  }

  std::expected<uint64_t, std::string> add(LogSourceSpec i_spec) override {
    std::string call = (i_spec.engine ? "add remote " : "add ") + i_spec.title;
    for (const std::string& file : i_spec.files) {
      call += " " + file;
    }
    calls.push_back(std::move(call));
    added.push_back(std::move(i_spec));
    return added.size();
  }
  std::expected<void, std::string> open(const uint64_t i_source) override {
    calls.push_back("open " + std::to_string(i_source));
    if (!openError.empty()) {
      return std::unexpected(openError);
    }
    return {};
  }
  void remove(const uint64_t i_source) override {
    calls.push_back("remove " + std::to_string(i_source));
  }
  void report(const LogSaveReport& i_report) override {
    if (i_report.save == endedSave) {
      return;  // the end of the task, after its own word
    }
    endedSave = i_report.save;
    const char* const names[] = {"runs", "done", "failed", "cancelled"};
    calls.push_back(std::string("save ") + names[i_report.state] + " " +
                    i_report.text);
  }

  std::shared_ptr<FileJob> chooseSaveFile(const std::string& i_name) override {
    return ended("choose " + i_name, i_name);
  }
  std::expected<void, std::string> openUrl(const std::string& i_url) override {
    calls.push_back("url " + i_url);
    return {};
  }
};

struct Rig {
  FakeApp app;
  PluginHelpers helpers;
  test::Loaded loaded;

  Rig() {
    helpers.processes = &app;
    const std::filesystem::path folder =
        std::filesystem::path(IV_SOURCE_DIR) / "sdk/lua/examples/remote-logs";
    Limits limits;
    limits.clock = loaded.clock.function();
    Manifest manifest;
    manifest.name = "remote-logs";
    manifest.title = "Remote logs";
    manifest.entryPoint = "main.lua";
    manifest.files = {"main.lua"};
    manifest.assets = {"bin/remote.js", "bin/remote.py"};
    PluginChannels& channels = loaded.device.channels();
    channels.temp = &app;
    channels.sources = &app;
    channels.system = &app;
    loaded.plugin =
        LuaPlugin::load(manifest, folder, limits,
                        {.index = 0U,
                         .scenes = {&loaded.scene, &loaded.secondScene},
                         .channels = &channels,
                         .options = &loaded.options,
                         .helpers = &helpers});
    loaded.plugin->showPage("tickets");
    tick();
  }

  void tick() {
    loaded.ticks(3U);
    INFO(loaded.error());
    REQUIRE(loaded.error().empty());
  }
  const Component& root() const {
    const Component* const tree = loaded.plugin->pageTree("tickets");
    REQUIRE(tree != nullptr);
    return *tree;
  }
  // Types the ticket, and presses a button: 1 is Download, 2 is Read on server.
  void press(const std::string& i_ticket, const size_t i_button) {
    const auto& row = root().children.at(0U)->children;
    // As the window does when the user types.
    std::get<TextField>(row.at(0U)->node).value = i_ticket;
    loaded.plugin->handle({.component = row.at(i_button),
                           .kind = COMPONENT_EVENT_KIND_PRESSED,
                           .value = {}});
    tick();
  }
  // The helper that runs says these lines, and ends.
  void answer(const std::string& i_lines) {
    REQUIRE_FALSE(app.helpers.empty());
    app.helpers.back()->give(STREAM_CHANNEL_STDOUT, i_lines);
    app.helpers.back()->exit(0);
    app.helpers.back()->end();
    tick();
  }
  Lines taken() { return std::exchange(app.calls, {}); }
  std::string status() const {
    return std::get<Text>(root().children.at(2U)->node).text;
  }
};

// The call of a helper, with the server that the plugin takes by itself.
std::string spawned(const std::string& i_command, const std::string& i_rest) {
  return "spawn " + i_command + " http://localhost:8765" + i_rest;
}

}  // namespace

TEST_CASE("Example remote-logs: downloads a ticket, shows it and saves it") {
  Rig rig;
  rig.press(" T-1 ", 1U);
  CHECK(rig.taken() ==
        Lines{"create log.txt", spawned("download", " T-1 temp1")});
  rig.app.helpers.back()->give(STREAM_CHANNEL_STDOUT, "share 0.25\n");
  rig.tick();
  const auto& bar = std::get<Progress>(rig.root().children.at(1U)->node);
  CHECK(bar.value == 0.25);
  rig.answer("saved\n");
  CHECK(rig.taken() == Lines{"add T-1 temp1", "open 1"});
  CHECK(rig.status().empty());

  REQUIRE(rig.app.added.at(0U).canSave);
  rig.loaded.plugin->startLogSave({.source = 1U, .save = 1U});
  rig.tick();
  CHECK(rig.taken().at(1U) == "save done log.txt");
  rig.app.saveAsError = "cancelled";
  rig.loaded.plugin->startLogSave({.source = 1U, .save = 2U});
  rig.tick();
  CHECK(rig.taken().at(1U) == "save cancelled ");
}

TEST_CASE("Example remote-logs: a failed download leaves no file") {
  Rig rig;
  rig.press("T-1", 1U);
  rig.taken();
  rig.answer("share 0.5\nerror no ticket T-1\n");
  CHECK(rig.taken() == Lines{"remove file temp1"});
  CHECK(rig.status() == "Not opened: no ticket T-1");
}

TEST_CASE("Example remote-logs: reads on the server, and saves with a link") {
  Rig rig;
  rig.press("T-1", 2U);
  rig.answer("name T-1/a\nname T-1/b\n");
  CHECK(rig.taken() == Lines{spawned("names", " T-1"), spawned("engine", ""),
                             "add remote T-1 T-1/a T-1/b", "open 1"});

  rig.loaded.plugin->startLogSave({.source = 1U, .save = 1U});
  rig.tick();
  rig.answer("link https://x/save/1\n");
  CHECK(rig.taken() ==
        Lines{spawned("link", " T-1"), "url https://x/save/1", "save done "});

  rig.loaded.plugin->logSourceClosed(
      {.source = 1U, .end = LOG_SOURCE_END_LOST});
  rig.tick();
  CHECK(test::has(rig.status(), "lost"));
}

TEST_CASE("Example remote-logs: a source that does not open is removed") {
  Rig rig;
  rig.app.openError = "lost";
  rig.press("T-1", 2U);
  rig.answer("name T-1/a\n");
  CHECK(rig.taken().back() == "remove 1");
  CHECK(rig.status() == "Not opened: lost");
}

}  // namespace iv::plugin

#endif
