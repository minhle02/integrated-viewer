// The logs that the plugins add, over an engine in the app that the test plays
// and helpers that it plays too. The logcat app is the real one.
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "InlineExecutor.h"
#include "PluginTempFiles.h"
#include "PluginTestSupport.h"
#include "WindowLogSources.h"
#include "iv/logcat/app/AppUpdate.h"
#include "iv/logcat/wire/Wire.h"
#include "iv/mvu/Compose.h"
#include "support/Required.h"

namespace iv::apps {
namespace {

using Calls = std::vector<std::string>;

class FakeEngine final : public logcat::Engine {
 public:
  std::expected<void, logcat::RequestError> post(
      logcat::Request i_request) override {
    posted.push_back(std::move(i_request));
    return {};
  }
  std::vector<logcat::Event> drain() override { return {}; }

  std::vector<logcat::Request> posted;
};

// No file is made or read here: only the paths matter.
struct NoStore final : ports::FolderStore {
  bool makes = false;  // a folder, in name
  Calls removals;
  size_t inUse = 0U;  // how many removals are refused first
  static base::Error none() { return {base::ERROR_CODE_NOT_FOUND, "none"}; }

  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const ports::FileRef& /*i_file*/) override {
    return std::unexpected(none());
  }
  std::expected<std::string, base::Error> identity(
      const ports::FileRef& /*i_file*/) override {
    return std::unexpected(none());
  }
  std::expected<bool, base::Error> makeFolder(
      const std::filesystem::path& /*i_folder*/) override {
    if (!makes) {
      return std::unexpected(none());
    }
    return true;
  }
  std::expected<std::vector<std::filesystem::path>, base::Error> folders(
      const std::filesystem::path& /*i_folder*/) override {
    return std::unexpected(none());
  }
  std::expected<std::vector<std::filesystem::path>, base::Error> files(
      const std::filesystem::path& /*i_folder*/) override {
    return std::unexpected(none());
  }
  std::expected<ports::RemoveOutcome, base::Error> removeFolder(
      const std::filesystem::path& i_folder) override {
    removals.push_back(i_folder.generic_string());
    return removals.size() <= inUse ? ports::REMOVE_OUTCOME_IN_USE
                                    : ports::REMOVE_OUTCOME_REMOVED;
  }
};

// A message as a helper carries it.
std::string framed(const std::vector<std::byte>& i_message) {
  std::string bytes;
  for (size_t at = 0U; at < 4U; ++at) {
    bytes += static_cast<char>((i_message.size() >> (at * 8U)) & 0xFFU);
  }
  for (const std::byte each : i_message) {
    bytes += static_cast<char>(each);
  }
  return bytes;
}

std::string eventsOf(const std::vector<logcat::Event>& i_events) {
  return framed(logcat::Wire::encode(i_events));
}

// The requests that the app wrote to a helper.
std::vector<logcat::Request> requestsOf(const plugin::FakeStream& i_helper) {
  std::vector<logcat::Request> requests;
  std::span<const char> bytes(i_helper.written);
  while (!bytes.empty()) {
    REQUIRE(bytes.size() >= 4U);
    size_t size = 0U;
    for (size_t at = 0U; at < 4U; ++at) {
      size |= static_cast<size_t>(static_cast<unsigned char>(bytes[at]))
              << (at * 8U);
    }
    REQUIRE(bytes.size() >= 4U + size);
    const auto message = std::as_bytes(bytes.subspan(4U, size));
    auto request = logcat::Wire::decodeRequest(
        std::vector<std::byte>(message.begin(), message.end()));
    REQUIRE(request);
    requests.push_back(std::move(*request));
    bytes = bytes.subspan(4U + size);
  }
  return requests;
}

struct Rig {
  plugin::TempFolder root;
  plugin::RecordingDevice device;
  FakeEngine local;
  uint32_t wakes = 0U;
  bridge::EngineSwitch engines{local, [this] { ++wakes; }};
  logcat::AppState state;
  std::vector<logcat::AppMsg> sent;
  uint32_t shows = 0U;
  Calls errors;  // the error lines of the helpers
  std::unique_ptr<plugin::PluginHost> host;
  NoStore store;
  logcat::InlineExecutor pool;
  std::unique_ptr<PluginTempFiles> tempFiles;
  std::unique_ptr<WindowLogSources> sources;

  explicit Rig(const std::string& i_script = {}, const bool i_paths = true) {
    root.write("plugins/p/plugin.toml",
               "name = \"p\"\ntitle = \"P\"\nentry_point = \"main.lua\"\n"
               "files = [\"main.lua\"]\n");
    root.write("plugins/p/main.lua",
               "local function say(...) adbDeviceChannel.shell(table.concat("
               "{...}, ' ')) end\n" +
                   i_script);
    // A clock that stands: a task never uses up its time in a frame.
    plugin::Limits limits;
    limits.clock = [] { return plugin::TimePoint(); };
    host = std::make_unique<plugin::PluginHost>(
        std::vector<std::filesystem::path>{root.path() / "plugins"}, limits);
    host->setAdbDeviceChannel(&device.adb());
    tempFiles = std::make_unique<PluginTempFiles>(
        store, "base/temp", pool,
        [](const std::function<void()>& i_answer) { i_answer(); },
        [](const std::vector<ports::FileRef>&, const std::string&,
           const PluginTempFiles::Saved&) {},
        *host);
    sources = std::make_unique<WindowLogSources>(WindowLogSources::Window{
        .engines = engines,
        .host = *host,
        .tempFiles = *tempFiles,
        .opensPaths = i_paths,
        .read = [this]() -> const logcat::AppState& { return state; },
        .send =
            [this](logcat::AppMsg i_msg) { sent.push_back(std::move(i_msg)); },
        .showLog = [this] { ++shows; },
        .wake = [this] { ++wakes; }});
    REQUIRE_FALSE(host->plugins().front()->error());
  }

  // Applies a message of the user, as the runtime does.
  void apply(const logcat::AppMsg& i_msg) {
    for (const logcat::Cmd& cmd :
         mvu::Compose::child<logcat::AppUpdate>(state, i_msg)) {
      if (const auto* const post = std::get_if<logcat::PostRequest>(&cmd)) {
        REQUIRE(engines.post(post->request));
      }
      if (const auto* const save = std::get_if<logcat::SaveSource>(&cmd)) {
        sources->saveFiles(save->files);
      }
      if (const auto* const open = std::get_if<logcat::OpenSource>(&cmd)) {
        sources->openFiles(open->files);
      }
      if (const auto* const remove = std::get_if<logcat::RemoveSource>(&cmd)) {
        sources->removeSource(remove->source);
      }
    }
  }
  // One frame: the events and the messages go to the app, then the sources
  // are polled, and the plugins run.
  void frame() {
    for (logcat::Event& event : engines.drain()) {
      apply(logcat::EngineEvent{std::move(event)});
    }
    for (const logcat::AppMsg& msg : std::exchange(sent, {})) {
      apply(msg);
    }
    sources->poll();
    host->tick();
  }
  void openFile() {
    apply(logcat::ToFiles{
        logcat::FilesGiven{{{ports::VOLUME_ID_FILES, "/own.log"}}}});
  }

  // Adds a source with an engine, whose helper the test plays.
  uint64_t addRemote(const std::shared_ptr<plugin::FakeStream>& i_helper,
                     const std::string& i_title = "R") {
    i_helper->open();
    const auto added =
        sources->add({.plugin = "p",
                      .title = i_title,
                      .files = {"z.log", "a.log"},
                      .engine = i_helper,
                      .log = [this](const std::string_view i_line) {
                        errors.emplace_back(i_line);
                      }});
    REQUIRE(added);
    return *added;
  }
};

std::string failureOf(const logcat::AppState& i_state) {
  const auto* const failed =
      std::get_if<logcat::FilesFailed>(&i_state.files.phase);
  return failed != nullptr ? failed->error.message : std::string();
}

// The first load of an engine has so many lines now.
logcat::LoadProgress progressOf(const uint64_t i_lines) {
  logcat::LoadProgress progress;
  progress.run = 1U;
  progress.lineCount = i_lines;
  return progress;
}

}  // namespace

TEST_CASE("WindowLogSources: files for the engine of the app") {
  Rig rig;
  const auto added = rig.sources->add(
      {.plugin = "p",
       .title = "T-1",
       .files = {"base/temp/p/12/b.log",
                 (rig.root.path() / "a.log").generic_string()}});
  REQUIRE(added);
  REQUIRE(rig.sources->open(*added));
  CHECK(rig.shows == 1U);
  rig.frame();
  // In the order that the plugin gave, with no question to the user.
  CHECK_FALSE(rig.state.files.ordering);
  CHECK(testsupport::Required::of(rig.state.source).title == "T-1");
  REQUIRE(rig.local.posted.size() == 1U);
  const auto& open = std::get<logcat::OpenFiles>(rig.local.posted[0]);
  REQUIRE(open.files.size() == 2U);
  CHECK(open.files[0].volume == ports::VOLUME_ID_TEMP);
  CHECK(open.files[0].path == "base/temp/p/12/b.log");
  CHECK(open.files[1].volume == ports::VOLUME_ID_FILES);

  rig.sources->remove(*added);
  rig.frame();
  CHECK_FALSE(rig.state.source);
  CHECK(rig.state.files.open.empty());
  CHECK(rig.sources->open(*added).error() == "lost");
}

TEST_CASE("WindowLogSources: a path that is not a temporary file") {
  const auto add = [](Rig& o_rig, const std::string& i_path) {
    return o_rig.sources->add({.plugin = "p", .title = "T", .files = {i_path}});
  };
  Rig disk;
  CHECK(add(disk, "some.log").error() == "not a full path: some.log");
  // On the web, no other path is one of the engine.
  Rig web({}, false);
  CHECK(add(web, "base/temp/other/12/b.log").error() ==
        plugin::LogSources::NOT_OWN);
  CHECK(add(web, "/a.log").error() == plugin::LogSources::NOT_OWN);
}

TEST_CASE("WindowLogSources: an engine over a helper reads its files") {
  Rig rig;
  const auto helper = std::make_shared<plugin::FakeStream>();
  const uint64_t source = rig.addRemote(helper);
  CHECK(helper->written.empty());
  rig.openFile();  // load 1 of the app
  REQUIRE(rig.sources->open(source));
  rig.frame();
  const auto requests = requestsOf(*helper);
  REQUIRE(requests.size() == 1U);
  const auto& open = std::get<logcat::OpenFiles>(requests[0]);
  REQUIRE(open.files.size() == 2U);
  CHECK(open.files[0].volume == ports::VOLUME_ID_HOST);
  CHECK(open.files[0].path == "z.log");

  // Two messages that come in parts, as a pipe cuts them.
  const std::string bytes =
      eventsOf({progressOf(10U)}) + eventsOf({progressOf(20U)});
  const size_t cut = bytes.size() / 2U + 2U;
  for (const std::string& part :
       {bytes.substr(0U, 2U), bytes.substr(2U, cut - 2U)}) {
    helper->give(plugin::STREAM_CHANNEL_STDOUT, part);
    rig.frame();
    rig.frame();
  }
  CHECK(testsupport::Required::of(rig.state.files.progress).lineCount == 10U);
  helper->give(plugin::STREAM_CHANNEL_STDOUT, bytes.substr(cut));
  rig.frame();
  rig.frame();
  CHECK(testsupport::Required::of(rig.state.files.progress).lineCount == 20U);
  CHECK(rig.state.run == 2U);

  rig.sources->remove(source);
  CHECK(helper->closed);
  rig.frame();
  CHECK(rig.state.files.open.empty());
  CHECK(failureOf(rig.state).empty());
}

TEST_CASE("WindowLogSources: the end of the helper is the loss of the engine") {
  Rig rig;
  const auto helper = std::make_shared<plugin::FakeStream>();
  const uint64_t source = rig.addRemote(helper);
  REQUIRE(rig.sources->open(source));
  rig.frame();
  std::string reason;
  SECTION("the last line of its error output is the reason") {
    helper->give(plugin::STREAM_CHANNEL_STDOUT, eventsOf({progressOf(7U)}));
    helper->give(plugin::STREAM_CHANNEL_STDERR, "trying\nno access\n\n");
    helper->end();
    reason = "no access";
  }
  SECTION("with no such line, its exit code") {
    helper->exit(3);
    helper->end();
    reason = "the helper ended with 3";
  }
  SECTION("what it gives is not a message") {
    helper->give(plugin::STREAM_CHANNEL_STDOUT, framed({std::byte{1}}));
    reason = "what is not a message";
  }
  SECTION("a message is too long") {
    helper->give(plugin::STREAM_CHANNEL_STDOUT, "\xFF\xFF\xFF\xFF");
    reason = "too long";
  }
  rig.frame();
  rig.frame();
  CHECK(failureOf(rig.state).contains(reason));
  if (reason == "no access") {
    // What it gave before counts.
    CHECK(testsupport::Required::of(rig.state.files.progress).lineCount == 7U);
    CHECK(rig.errors == Calls{"trying", "no access", ""});
  }
  CHECK(helper->closed);
  CHECK(rig.sources->open(source).error() == "lost");
  // The engine of the app takes the next log.
  rig.openFile();
  CHECK(std::holds_alternative<logcat::OpenFiles>(rig.local.posted.back()));
}

TEST_CASE("WindowLogSources: two engines, and each opens again") {
  Rig rig;
  const auto first = std::make_shared<plugin::FakeStream>();
  const auto second = std::make_shared<plugin::FakeStream>();
  const uint64_t one = rig.addRemote(first, "1");
  const uint64_t two = rig.addRemote(second, "2");
  for (const uint64_t source : {one, two, one}) {
    REQUIRE(rig.sources->open(source));
    rig.frame();
  }
  CHECK(testsupport::Required::of(rig.state.source).title == "1");
  const auto opens = [](const plugin::FakeStream& i_helper) {
    return std::ranges::count_if(
        requestsOf(i_helper), [](const logcat::Request& i_request) {
          return std::holds_alternative<logcat::OpenFiles>(i_request);
        });
  };
  CHECK(opens(*first) == 2);
  CHECK(opens(*second) == 1);
  // The one that does not show goes without a word.
  second->end();
  rig.frame();
  rig.frame();
  CHECK(failureOf(rig.state).empty());
}

namespace {

// The note of the last save, as the status line has it.
std::string noteOf(const logcat::AppState& i_state) {
  const logcat::SavePhase& phase = i_state.save.phase;
  if (const auto* const saved = std::get_if<logcat::SaveSaved>(&phase)) {
    return "saved " + saved->destination.string();
  }
  if (const auto* const failed = std::get_if<logcat::SaveFailed>(&phase)) {
    return "failed " + failed->error.message;
  }
  if (const auto* const writing = std::get_if<logcat::SaveWriting>(&phase)) {
    return writing->done ? std::format("{:.1f}", *writing->done) : "writing";
  }
  return "idle";
}

// A plugin with one log that shows. Its onSave has i_body.
struct SaveRig : Rig {
  explicit SaveRig(const std::string& i_body)
      : Rig("plugin.onStart(function()\n"
            "  local path = tempFiles.create('a.log')\n"
            "  source = logcat.addSource{ title = 'T', files = { path },\n"
            "    onSave = function(status, files)\n" +
            i_body +
            "\n    end }\n"
            "  source:open()\n"
            "end)\n") {
    store.makes = true;
    frame();
    frame();
    frame();
    REQUIRE(state.source);
  }
  void press() {
    apply(logcat::ToSave{logcat::SaveSourcePressed{
        {testsupport::Required::of(state.source).source, state.files.open}}});
  }
};

}  // namespace

TEST_CASE("WindowLogSources: the plugin saves, and the app shows it") {
  SaveRig rig(
      "status:progress(0.5) task.sleep(0) task.sleep(0) status:done('a.log')");
  CHECK(testsupport::Required::of(rig.state.source).canSave);
  rig.press();
  CHECK(noteOf(rig.state) == "writing");
  rig.frame();
  rig.press();  // one at a time
  rig.frame();
  CHECK(noteOf(rig.state) == "0.5");
  // Another log does not stop it.
  rig.openFile();
  rig.frame();
  rig.frame();
  CHECK(noteOf(rig.state) == "saved a.log");
  rig.openFile();
  CHECK(noteOf(rig.state) == "idle");
}

TEST_CASE("WindowLogSources: a save ends with its source") {
  SaveRig rig("task.sleep(0) task.sleep(0) status:done('never')");
  rig.press();
  rig.frame();
  SECTION("the plugins load again") {
    rig.host->reload();
    rig.frame();
    CHECK(noteOf(rig.state) == "failed the source was removed");
  }
  SECTION("the source went before the save could start") {
    for (uint32_t i = 0U; i < 4U; ++i) {
      rig.frame();
    }
    CHECK(noteOf(rig.state) == "saved never");
    rig.press();
    rig.sources->remove(1U);
    rig.frame();
    rig.frame();
    CHECK(noteOf(rig.state) == "failed the source of this log is gone");
  }
}

TEST_CASE("WindowLogSources: the tree shows, opens and saves the sources") {
  SaveRig rig(R"(status:done(files[1]:match('[^/\\]+$')))");
  rig.frame();
  REQUIRE(rig.state.explorer.sources.size() == 1U);
  const logcat::SourceEntry& entry = rig.state.explorer.sources[0].entry;
  CHECK(entry.title == "T");
  CHECK(entry.canSave);
  // Another log shows, and the source saves and opens from the tree.
  rig.openFile();
  rig.frame();
  rig.apply(logcat::ToExplorer{logcat::SourceTicked{entry.id}});
  rig.apply(logcat::ToExplorer{logcat::SaveTickedPressed{}});
  rig.frame();
  rig.frame();
  CHECK(noteOf(rig.state) == "saved a.log");
  CHECK_FALSE(rig.state.source);
  rig.apply(logcat::ToExplorer{logcat::OpenPressed{}});
  rig.frame();
  rig.frame();
  CHECK(testsupport::Required::of(rig.state.source).title == "T");
  CHECK(rig.state.files.open.size() == 1U);

  rig.sources->remove(entry.id);
  rig.frame();
  rig.frame();
  CHECK(rig.state.explorer.sources.empty());
  CHECK(rig.store.removals.empty());  // the plugin removes its own files
}

TEST_CASE("WindowLogSources: the user deletes a download") {
  SaveRig rig("");
  rig.frame();
  const uint64_t id = rig.state.explorer.sources.at(0).entry.id;
  const auto press = [&] {
    rig.apply(logcat::ToExplorer{logcat::SourceRemovePressed{id}});
    rig.apply(logcat::ToExplorer{logcat::SourceDeleteConfirmed{}});
  };
  SECTION("the log closes first") {
    press();
    rig.frame();
    CHECK(rig.store.removals.empty());
    rig.frame();
    CHECK(rig.store.removals.size() == 1U);
    CHECK_FALSE(rig.state.source);
    CHECK(rig.state.explorer.sources.empty());
    CHECK(rig.sources->open(id).error() == "removed");
    rig.frame();
    rig.frame();
    CHECK(rig.store.removals.size() == 1U);
    CHECK_FALSE(rig.state.explorer.problem);
  }
  SECTION("a file that is in use for a moment") {
    rig.store.inUse = 2U;
    press();
    for (uint32_t i = 0U; i < 8U; ++i) {
      rig.frame();
    }
    CHECK(rig.store.removals.size() == 3U);
    CHECK_FALSE(rig.state.explorer.problem);
  }
  SECTION("a file that stays in use") {
    rig.store.inUse = 1000U;
    press();
    for (uint32_t i = 0U; i < 100U; ++i) {
      rig.frame();
    }
    CHECK(rig.store.removals.size() < 100U);
    CHECK(testsupport::Required::of(rig.state.explorer.problem).message ==
          "a.log is not deleted: in use");
  }
}

TEST_CASE("WindowLogSources: the plugin hears that the user removed it") {
  Rig rig(
      "plugin.onStart(function()\n"
      "  local s = logcat.addSource{ title = 'T', files = {\n"
      "    tempFiles.create('a.log') }, onClosed = function(why)\n"
      "      say(why) end }\n"
      "end)\n");
  rig.store.makes = true;
  for (uint32_t i = 0U; i < 4U; ++i) {
    rig.frame();
  }
  REQUIRE(rig.state.explorer.sources.size() == 1U);
  // It did not show.
  rig.sources->removeSource(rig.state.explorer.sources[0].entry.id);
  rig.frame();
  rig.frame();
  CHECK(rig.device.calls == Calls{"shell removed"});
}

TEST_CASE("WindowLogSources: an error of onSave fails the save only") {
  SaveRig rig("error('wrong')");
  rig.press();
  rig.frame();
  rig.frame();
  CHECK(noteOf(rig.state).contains("wrong"));
  CHECK(rig.state.source);
  CHECK_FALSE(rig.host->plugins().front()->error());
}

TEST_CASE("WindowLogSources: the plugin hears that another log shows") {
#if defined(_WIN32)
  const std::string root = "C:/";
#else
  const std::string root = "/";
#endif
  Rig rig("local ROOT = '" + root + "'" + R"(
    local function add(name)
      return logcat.addSource{ title = name, files = { ROOT .. name },
        onClosed = function(why) say(name, why) end }
    end
    plugin.onStart(function()
      a, b = add("a"), add("b")
      a:open()
      task.sleep(0)
      b:open()
    end)
  )");
  rig.frame();
  CHECK(rig.device.calls.empty());
  rig.frame();
  rig.frame();
  CHECK(rig.device.calls == Calls{"shell a replaced"});
  CHECK(testsupport::Required::of(rig.state.source).title == "b");

  SECTION("the user opens a file") {
    rig.openFile();
    rig.frame();
    CHECK(rig.device.calls == Calls{"shell a replaced", "shell b replaced"});
  }
  SECTION("the user closes the log") {
    rig.apply(logcat::ToFiles{logcat::FilesClosePressed{}});
    rig.frame();
    CHECK(rig.device.calls == Calls{"shell a replaced", "shell b replaced"});
  }
  SECTION("the plugins load again") {
    rig.host->reload();
    CHECK(rig.sent.size() == 1U);  // the log that shows closes
    CHECK(rig.device.calls.size() == 1U);
  }
  rig.frame();
  CHECK(rig.device.calls.size() <= 2U);
}

}  // namespace iv::apps
