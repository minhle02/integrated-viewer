// The example plugin remote-logs, with helpers, files and a viewer that the
// test plays. Its helpers have tests of their own: remoteLogsWorker.spec.ts
// and test_remote_logs.py.
#include <catch2/catch_test_macros.hpp>
#include <expected>
#include <filesystem>
#include <format>
#include <map>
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
  uint64_t lastNumber = 0U;
  Lines files;  // of earlier runs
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
    const std::string path = "temp/remote-logs/" +
                             std::to_string(++lastNumber) + "/" +
                             i_request.name;
    return ended("create " + i_request.name, path);
  }
  std::shared_ptr<FileJob> list(const std::string& /*i_plugin*/) override {
    auto job = ended("list", "");
    job->list = files;
    return job;
  }
  std::shared_ptr<FileJob> remove(const TempFileRef& i_file) override {
    return ended("remove file " + i_file.path, "");
  }
  std::shared_ptr<FileJob> saveAs(const TempFileSave& i_save) override {
    std::string call = "saveAs " + i_save.name;
    for (const std::string& path : i_save.paths) {
      call += " " + path;
    }
    return ended(call, i_save.name, saveAsError);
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

// What an earlier run left: paths, and keys with their values in storage.
struct Earlier {
  Lines files{};
  Lines notes{};
  std::map<std::string, std::string> arguments{};  // of the site
};

struct Rig {
  FakeApp app;
  PluginHelpers helpers;
  test::Loaded loaded;

  explicit Rig(const Earlier& i_earlier = {}) {
    app.files = i_earlier.files;
    for (size_t at = 0U; at + 1U < i_earlier.notes.size(); at += 2U) {
      REQUIRE(loaded.storage.write({"remote-logs", i_earlier.notes[at]},
                                   i_earlier.notes[at + 1U]));
    }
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
                         .helpers = &helpers,
                         .storage = &loaded.storage,
                         .arguments = i_earlier.arguments});
    if (i_earlier.arguments.empty()) {
      loaded.plugin->showPage("tickets");
    }
    tick();
    REQUIRE(app.calls.at(0U) == "list");
    app.calls.erase(app.calls.begin());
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

namespace {

constexpr const char* FIRST = "temp/remote-logs/1/a.log";
constexpr const char* SECOND = "temp/remote-logs/2/b.log";

// Downloads T-1, which has two logs.
void downloadBoth(Rig& o_rig) {
  o_rig.press(" T-1 ", 1U);
  o_rig.answer("name T-1/a\nname T-1/b\n");
  CHECK(o_rig.taken() ==
        Lines{spawned("names", " T-1"), "create a.log",
              spawned("download", std::format(" T-1 {} T-1/a", FIRST))});
  o_rig.app.helpers.back()->give(STREAM_CHANNEL_STDOUT, "share 0.5\n");
  o_rig.tick();
  const auto& bar = std::get<Progress>(o_rig.root().children.at(1U)->node);
  CHECK(bar.value == 0.25);
  o_rig.answer("saved\n");
  CHECK(o_rig.taken() ==
        Lines{"create b.log",
              spawned("download", std::format(" T-1 {} T-1/b", SECOND))});
  o_rig.answer("saved\n");
  CHECK(o_rig.taken() ==
        Lines{std::format("add T-1 {} {}", FIRST, SECOND), "open 1"});
  CHECK(o_rig.status().empty());
}

}  // namespace

TEST_CASE("Example remote-logs: downloads a ticket, shows it and saves it") {
  Rig rig;
  downloadBoth(rig);
  REQUIRE(rig.app.added.at(0U).canSave);
  rig.loaded.plugin->startLogSave(
      {.source = 1U, .save = 1U, .files = {FIRST, SECOND}});
  rig.tick();
  CHECK(rig.taken() == Lines{std::format("saveAs T-1.log {} {}", FIRST, SECOND),
                             "save done T-1.log"});
  rig.app.saveAsError = "cancelled";
  rig.loaded.plugin->startLogSave(
      {.source = 1U, .save = 2U, .files = {SECOND}});
  rig.tick();
  CHECK(rig.taken() ==
        Lines{std::format("saveAs b.log {}", SECOND), "save cancelled "});

  // It opens again with no new download, until the user deletes it.
  rig.press("T-1", 1U);
  CHECK(rig.taken() == Lines{"open 1"});
  CHECK(rig.loaded.storage.read({"remote-logs", "download-1"}));
  rig.loaded.plugin->logSourceClosed(
      {.source = 1U, .end = LOG_SOURCE_END_REMOVED});
  rig.tick();
  CHECK_FALSE(rig.loaded.storage.read({"remote-logs", "download-1"}));
  rig.press("T-1", 1U);
  CHECK(rig.taken() == Lines{spawned("names", " T-1")});
}

TEST_CASE("Example remote-logs: the downloads of an earlier run come back") {
  // Of the ticket T 2, a file is gone. 5 has no note: it is not complete.
  Rig rig({.files = {FIRST, SECOND, "temp/remote-logs/3/c.log",
                     "temp/remote-logs/5/d.log"},
           .notes = {"download-1", "1 2|T 1", "download-3", "3 4|T 2"}});
  CHECK(rig.taken() == Lines{std::format("add T 1 {} {}", FIRST, SECOND)});
  rig.press("T 1", 1U);
  CHECK(rig.taken() == Lines{"open 1"});
}

TEST_CASE("Example remote-logs: a failed download leaves no file") {
  Rig rig;
  rig.press("T-1", 1U);
  rig.answer("name T-1/a\nname T-1/b\n");
  rig.answer("saved\n");
  rig.taken();
  rig.answer("share 0.5\nerror no ticket T-1\n");
  CHECK(rig.taken() == Lines{std::format("remove file {}", FIRST),
                             std::format("remove file {}", SECOND)});
  CHECK(rig.status() == "Not opened: no ticket T-1");
}

TEST_CASE("Example remote-logs: reads on the server, and saves with a link") {
  Rig rig;
  rig.press("T-1", 2U);
  rig.answer("name T-1/a\nname T-1/b\n");
  CHECK(rig.taken() == Lines{spawned("names", " T-1"), spawned("engine", ""),
                             "add remote T-1 T-1/a T-1/b", "open 1"});

  rig.loaded.plugin->startLogSave(
      {.source = 1U, .save = 1U, .files = {"T-1/b"}});
  rig.tick();
  rig.answer("link https://x/save/1\n");
  CHECK(rig.taken() == Lines{spawned("link", " T-1 T-1/b"),
                             "url https://x/save/1", "save done "});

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

TEST_CASE("Example remote-logs: opens the ticket that the site gives") {
  Rig rig({.files = {FIRST},
           .notes = {"download-1", "1|T 1"},
           .arguments = {{"ticket", "T-9"}}});
  CHECK(rig.taken() ==
        Lines{std::format("add T 1 {}", FIRST), spawned("names", " T-9")});
  SECTION("it opens") {
    rig.answer("name T-9/a\n");
    CHECK(rig.taken() ==
          Lines{spawned("engine", ""), "add remote T-9 T-9/a", "open 2"});
    CHECK_FALSE(rig.loaded.plugin->takeWantedPage());
  }
  SECTION("it does not open: the page shows, with the reason") {
    // The user looks at the page while the plugin still asks.
    rig.loaded.plugin->showPage("tickets");
    rig.tick();
    const auto& row = rig.root().children.at(0U)->children;
    CHECK_FALSE(row.at(1U)->common.enabled);
    rig.answer("error no ticket T-9\n");
    CHECK(rig.loaded.plugin->takeWantedPage() == "tickets");
    CHECK(rig.status() == "Not opened: no ticket T-9");
    CHECK(row.at(1U)->common.enabled);
    CHECK(std::get<TextField>(row.at(0U)->node).value == "T-9");
  }
}

}  // namespace iv::plugin

#endif
