// logcat.addSource, with the sources of a window that the test plays.
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <expected>
#include <format>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "LuaTestSupport.h"
#include "iv/plugin/core/Helpers.h"

namespace iv::plugin {
namespace {

using test::has;
using test::Loaded;
using Lines = std::vector<std::string>;

// Writes the calls down, and keeps what was added.
struct FakeSources final : LogSources {
  Lines calls;
  Lines reports;
  std::vector<LogSourceSpec> added;
  std::string refusal;  // of each call, if it is not empty

  std::expected<uint64_t, std::string> add(LogSourceSpec i_spec) override {
    std::string call = "add " + i_spec.plugin + " " + i_spec.title;
    for (const std::string& file : i_spec.files) {
      call += " " + file;
    }
    calls.push_back(std::move(call));
    if (!refusal.empty()) {
      return std::unexpected(refusal);
    }
    added.push_back(std::move(i_spec));
    return added.size();
  }
  std::expected<void, std::string> open(const uint64_t i_source) override {
    calls.push_back("open " + std::to_string(i_source));
    if (!refusal.empty()) {
      return std::unexpected(refusal);
    }
    return {};
  }
  void remove(const uint64_t i_source) override {
    calls.push_back("remove " + std::to_string(i_source));
  }
  void report(const LogSaveReport& i_report) override {
    const char* const names[] = {"runs", "done", "failed", "cancelled"};
    std::string call =
        std::format("save {} {}", i_report.save, names[i_report.state]);
    if (i_report.done) {
      call += std::format(" {:.2f}", *i_report.done);
    }
    reports.push_back(i_report.text.empty() ? call
                                            : call + " " + i_report.text);
  }
};

struct Ran {
  FakeSources sources;
  std::unique_ptr<Loaded> loaded;

  explicit Ran(const std::string& i_body)
      : loaded(
            test::load("plugin.onStart(function()\n" + i_body + "\nend)\n")) {
    loaded->device.channels().sources = &sources;
    loaded->tick(false);
  }

  // The log without the line of the load.
  Lines printed() const {
    Lines lines;
    for (const PluginLogLine& line : loaded->plugin->log().lines()) {
      if (line.level == PLUGIN_LOG_LEVEL_INFO &&
          !line.text.starts_with("loaded: ")) {
        lines.push_back(line.text);
      }
    }
    return lines;
  }
};

}  // namespace

TEST_CASE("Lua log sources: a source is added, opened and removed") {
  Ran ran(
      "local s = logcat.addSource{title='T-1', files={'a', 'b'}}\n"
      "print(s:open())\n"
      "s:remove()\n"
      "s:remove()\n"
      "print(s:open())");
  CHECK(ran.loaded->error().empty());
  CHECK(ran.sources.calls == Lines{"add tasks T-1 a b", "open 1", "remove 1"});
  CHECK(ran.printed() == Lines{"true", "nil\tremoved"});
}

TEST_CASE("Lua log sources: a refusal gives nil and the reason") {
  Ran ran(
      "s = logcat.addSource{title='T', files={'a'}}\n"
      "task.sleep(0)\n"
      "print(s:open())\n"
      "print(logcat.addSource{title='T', files={'a'}})");
  ran.sources.refusal = "lost";
  ran.loaded->tick(false);
  CHECK(ran.loaded->error().empty());
  CHECK(ran.printed() == Lines{"nil\tlost", "nil\tlost"});
}

TEST_CASE("Lua log sources: onClosed hears of its own source") {
  Ran ran(
      "logcat.addSource{title='A', files={'a'}, onClosed=function(why)\n"
      "  print('A', why) task.sleep(0) print('later')\n"
      "end}\n"
      "logcat.addSource{title='B', files={'b'}}");
  LuaPlugin& plugin = *ran.loaded->plugin;
  CHECK(plugin.logSourceClosed({1U, LOG_SOURCE_END_REPLACED}));
  CHECK(plugin.logSourceClosed({2U, LOG_SOURCE_END_REPLACED}));
  CHECK_FALSE(plugin.logSourceClosed({3U, LOG_SOURCE_END_REPLACED}));
  ran.loaded->tick(false);
  CHECK(ran.printed() == Lines{"A\treplaced", "later"});

  // After a loss, the source is no more.
  CHECK(plugin.logSourceClosed({1U, LOG_SOURCE_END_LOST}));
  CHECK(plugin.logSourceClosed({2U, LOG_SOURCE_END_LOST}));
  CHECK_FALSE(plugin.logSourceClosed({1U, LOG_SOURCE_END_LOST}));
  CHECK_FALSE(plugin.logSourceClosed({2U, LOG_SOURCE_END_LOST}));
  CHECK(ran.printed() == Lines{"A\treplaced", "later", "A\tlost"});
  plugin.stop();
  CHECK(ran.sources.calls.size() == 2U);
}

TEST_CASE("Lua log sources: a source that the user removed is gone") {
  Ran ran("logcat.addSource{title='A', files={'a'}, onClosed=print}");
  LuaPlugin& plugin = *ran.loaded->plugin;
  CHECK(plugin.logSourceClosed({1U, LOG_SOURCE_END_REMOVED}));
  CHECK_FALSE(plugin.logSourceClosed({1U, LOG_SOURCE_END_REMOVED}));
  CHECK(ran.printed() == Lines{"removed"});
}

TEST_CASE("Lua log sources: the sources go when the plugin stops or fails") {
  Ran ran(
      "logcat.addSource{title='A', files={'a'}, onClosed=function()\n"
      "  error('wrong')\n"
      "end}\n"
      "logcat.addSource{title='B', files={'b'}}");
  const Lines gone{"add tasks A a", "add tasks B b", "remove 1", "remove 2"};
  SECTION("it stops") {
    ran.loaded->plugin->stop();
    CHECK(ran.sources.calls == gone);
  }
  SECTION("onClosed fails") {
    ran.loaded->plugin->logSourceClosed({1U, LOG_SOURCE_END_REPLACED});
    CHECK(has(ran.loaded->error(), "wrong"));
    CHECK(ran.sources.calls == gone);
  }
}

TEST_CASE("Lua log sources: onSave tells how its save goes") {
  const auto save = [](const std::string& i_body, const uint32_t i_frames) {
    Ran ran("logcat.addSource{title='A', files={'a'}, onSave=function(s)\n" +
            i_body + "\nend}");
    REQUIRE(ran.sources.added.size() == 1U);
    CHECK(ran.sources.added[0].canSave);
    CHECK(ran.loaded->plugin->startLogSave({.source = 1U, .save = 7U}));
    for (uint32_t frame = 0U; frame < i_frames; ++frame) {
      ran.loaded->tick(false);
    }
    CHECK(ran.loaded->error().empty());
    return ran.sources.reports;
  };
  CHECK(save("s:progress() s:progress(0.5) task.sleep(0) s:progress(2)\n"
             "s:progress(0/0) s:done('a.log')",
             0U) == Lines{"save 7 runs", "save 7 runs 0.50"});
  // After its own word, the end of the task says nothing that counts.
  CHECK(save("s:progress() task.sleep(0) s:progress(2)\n"
             "s:progress(0/0) s:done('a.log')",
             1U) == Lines{"save 7 runs", "save 7 runs 1.00", "save 7 runs",
                          "save 7 done a.log", "save 7 done"});
  // The files to save come after the status.
  Ran files(
      "logcat.addSource{title='A', files={'a', 'b'}, onSave=function(s, "
      "files)\n"
      "  s:done(table.concat(files, '+'))\n"
      "end}");
  CHECK(files.loaded->plugin->startLogSave(
      {.source = 1U, .save = 1U, .files = {"b", "a"}}));
  CHECK(files.sources.reports.front() == "save 1 done b+a");
  CHECK(save("s:fail('no access')", 0U).front() == "save 7 failed no access");
  CHECK(save("s:cancel()", 0U).front() == "save 7 cancelled");
  // No word of its own.
  CHECK(save("task.sleep(0)", 1U) == Lines{"save 7 done"});
  // An error is the end of the save, and not of the plugin.
  const Lines failed = save("task.sleep(0) error('wrong')", 1U);
  REQUIRE(failed.size() == 1U);
  CHECK(has(failed[0], "save 7 failed"));
  CHECK(has(failed[0], "wrong"));
}

TEST_CASE("Lua log sources: a save that cannot start") {
  Ran ran(
      "logcat.addSource{title='A', files={'a'}}\n"
      "b = logcat.addSource{title='B', files={'b'}, onSave=function() end}\n"
      "task.sleep(0) b:remove()");
  LuaPlugin& plugin = *ran.loaded->plugin;
  CHECK_FALSE(ran.sources.added.at(0U).canSave);
  CHECK_FALSE(plugin.startLogSave({.source = 1U, .save = 1U}));
  CHECK(plugin.startLogSave({.source = 2U, .save = 2U}));
  ran.loaded->tick(false);
  CHECK_FALSE(plugin.startLogSave({.source = 2U, .save = 3U}));
}

TEST_CASE("Lua log sources: a mistake of the script is an error") {
  const auto errorOf = [](const std::string& i_table) {
    return Ran("logcat.addSource" + i_table).loaded->error();
  };
  CHECK(has(errorOf("('a')"), "needs a table"));
  CHECK(has(errorOf("{files={'a'}}"), "\"title\" is needed"));
  CHECK(has(errorOf("{title='T'}"), "\"files\" must be a list"));
  CHECK(has(errorOf("{title='T', files={}}"), "the list of files is empty"));
  CHECK(has(errorOf("{title='T', files={1}}"), "a file must be a string"));
  CHECK(has(errorOf("{title='T', files={'a'}, engine=1}"),
            "\"engine\" must be a helper"));
  CHECK(has(errorOf("{title='T', files={'a'}, onClosed=1}"),
            "\"onClosed\" must be a function"));
  CHECK(has(errorOf("{title='T', files={'a'}, onSave=1}"),
            "\"onSave\" must be a function"));
  CHECK(has(errorOf("{title='T', files={'a'}, more=1}"), "unknown field"));
  CHECK(has(test::load("logcat.addSource{title='T', files={'a'}}")->error(),
            "only in a task"));
}

TEST_CASE("Lua log sources: without a log, addSource gives a reason") {
  const auto loaded = test::load(
      "plugin.onStart(function()\n"
      "  print(logcat.addSource{title='T', files={'a'}})\n"
      "end)");
  loaded->tick(false);
  CHECK(loaded->error().empty());
  CHECK(has(loaded->plugin->log().lines().back().text, "no log"));
}

}  // namespace iv::plugin
