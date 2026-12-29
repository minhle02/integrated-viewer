// `logcat` and the field listener, through the host that the window uses.
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <format>
#include <memory>
#include <string>
#include <vector>

#include "FakeLog.h"
#include "PluginTestSupport.h"
#include "iv/plugin/host/PluginHost.h"
#include "support/Required.h"

namespace iv::plugin {
namespace {

using Calls = std::vector<std::string>;

// A window with one plugin, or more, whose clock the test moves.
struct Rig {
  TempFolder root;
  RecordingDevice device;
  test::FakeLog log;
  std::shared_ptr<TimePoint> now = std::make_shared<TimePoint>();
  std::unique_ptr<PluginHost> host;

  explicit Rig(const std::vector<std::string>& i_scripts) {
    for (size_t index = 0U; index < i_scripts.size(); ++index) {
      const std::string name = "p" + std::to_string(index);
      root.write(name + "/plugin.toml",
                 "name = \"" + name +
                     "\"\ntitle = \"P\"\nentry_point = "
                     "\"main.lua\"\nfiles = [\"main.lua\"]\n");
      root.write(name + "/main.lua",
                 "local function say(...) adbDeviceChannel.shell(table.concat("
                 "{...}, ' ')) end\n" +
                     i_scripts[index]);
    }
    Limits limits;
    limits.clock = [now = now] { return *now; };
    host = std::make_unique<PluginHost>(
        std::vector<std::filesystem::path>{root.path()}, limits);
    host->setAdbDeviceChannel(&device.adb());
    host->setLogAccess(&log);
    log.add(1320, 1321, "ActivityManager", "Start proc 77:com.foo/u0a1");
    log.add(1320, 1322, "ActivityManager", "idle");
    log.add(702, 702, "SurfaceFlinger", "frame");
  }

  std::string error(const size_t i_index = 0U) const {
    const auto& found = host->plugins()[i_index]->error();
    return found ? found->message : std::string();
  }
  // A frame, after the engine answered.
  void step() {
    log.answer(*host);
    host->tick();
  }
  void type(const std::string& i_text, const size_t i_cursor,
            const QuickSlot i_slot = QUICK_SLOT_PID) {
    host->seeLogField(LogFieldText{i_slot, i_text, i_cursor});
  }
  void type(const std::string& i_text) { type(i_text, i_text.size()); }
};

bool has(const std::string& i_text, const std::string& i_part) {
  return i_text.find(i_part) != std::string::npos;
}

std::string inTask(const std::string& i_body) {
  return "task.spawn(function()\n" + i_body + "\nend)";
}

// What the plugin with this body of a task says is wrong.
std::string mistake(const std::string& i_body) {
  Rig rig({inTask(i_body)});
  rig.host->tick();
  return rig.error();
}

std::string listener(const std::string& i_body) {
  return "plugin.registerLogcatFieldListener{ fields = { 'pid', 'tag' }, "
         "onEdit = function(field)\n" +
         i_body + "\nend }";
}

}  // namespace

TEST_CASE("logcat: the counts and the lines of a scan") {
  Rig rig({inTask(R"(
    local tags = logcat.countLinesByTagAndPid()
    for _, t in ipairs(tags) do
      say(t.tag, t.lines, table.concat(t.ids, ","), table.concat(t.idLines, ","))
    end
    say(tostring(tags.cut), tostring(logcat.isCurrent(tags)))
    say(table.concat(logcat.countLinesByTagAndTid()[1].ids, ","))
    local lines = logcat.findLines{ tag = "^Activity", limit = 5,
      message = { "^start proc", ignoreCase = true }, levels = { "I", "W" } }
    say(#lines)
    task.sleep(10)
    say(tostring(logcat.isCurrent(tags)))
  )")});
  rig.host->tick();
  REQUIRE(rig.error().empty());
  CHECK(rig.log.waiting.size() == 1U);
  rig.host->tick();  // no answer yet
  CHECK(rig.device.calls.empty());
  rig.step();
  rig.step();
  rig.log.cut = true;
  rig.step();
  CHECK(rig.error().empty());
  CHECK(rig.device.calls ==
        Calls{"shell ActivityManager 2 1320 2", "shell SurfaceFlinger 1 702 1",
              "shell false true", "shell 1321,1322", "shell 0"});
  REQUIRE(rig.log.asked.size() == 3U);
  const auto& find = std::get<LogFind>(rig.log.asked.back());
  CHECK(find.levels == "IW");
  CHECK(find.limit == 5U);
  CHECK(
      testsupport::Required::of(find.patterns[QUICK_SLOT_MESSAGE]).ignoreCase);
  CHECK_FALSE(find.patterns[QUICK_SLOT_PID].has_value());
  // One more line, and the answer is no longer of the whole log.
  rig.log.add(1, 1, "x", "y");
  *rig.now += std::chrono::milliseconds(10);
  rig.host->tick();
  CHECK(rig.device.calls.back() == "shell false");
}

TEST_CASE("logcat: why there is no answer") {
  const std::string script = inTask(R"(
    local tags, reason, message = logcat.countLinesByTagAndPid()
    say(tostring(tags), reason, message)
  )");
  SECTION("none is open") {
    Rig rig({script});
    rig.log.refusal = LogScanFailure{"no log", ""};
    rig.host->tick();
    CHECK(rig.device.calls == Calls{"shell nil no log "});
  }
  SECTION("the window has no log") {
    Rig rig({script});
    rig.host->setLogAccess(nullptr);
    rig.host->tick();
    CHECK(rig.device.calls == Calls{"shell nil no log "});
  }
  SECTION("it closed") {
    Rig rig({script});
    rig.log.failure = LogScanFailure{"closed", "gone"};
    rig.host->tick();
    rig.step();
    CHECK(rig.device.calls == Calls{"shell nil closed gone"});
  }
  SECTION("four scans wait") {
    Rig rig({"for i = 1, 4 do task.spawn(logcat.countLinesByTagAndPid) end\n" +
             script});
    rig.host->tick();
    CHECK(rig.device.calls == Calls{"shell nil busy "});
  }
}

TEST_CASE("logcat: a scan is forgotten with its task") {
  Rig rig({R"(
    local scan = task.spawn(logcat.countLinesByTagAndPid)
    task.spawn(function() task.sleep(5) scan:cancel() end)
  )"});
  rig.host->tick();
  REQUIRE(rig.log.waiting.size() == 1U);
  *rig.now += std::chrono::milliseconds(5);
  rig.host->tick();
  CHECK(rig.error().empty());
  CHECK(rig.log.forgotten.size() == 1U);
  CHECK(rig.log.waiting.empty());
}

TEST_CASE("logcat: the quick filter is read and set") {
  Rig rig({inTask(R"(
    local now = logcat.quickFilter()
    say(now.pid, tostring(now.tag))
    logcat.setQuickFilter{ pid = "", tag = "x" }
  )")});
  rig.log.quick = {"^1$", std::nullopt, std::nullopt, "m"};
  rig.host->tick();
  CHECK(rig.error().empty());
  CHECK(rig.device.calls == Calls{"shell ^1$ nil"});
  CHECK(rig.log.quick == QuickTexts{"", std::nullopt, "x", "m"});
}

TEST_CASE("logcat: mistakes stop the plugin") {
  CHECK(has(mistake("logcat.findLines{ tag = 'x' }"), "\"limit\" is needed"));
  CHECK(has(mistake("logcat.findLines{ limit = 10001 }"), "from 1 to 10000"));
  CHECK(has(mistake("logcat.findLines{ limit = 1, tagg = 'x' }"), "tagg"));
  CHECK(has(mistake("logcat.findLines{ limit = 1, levels = { 'X' } }"),
            "no level \"X\""));
  CHECK(has(mistake("logcat.findLines{ limit = 1, tag = 5 }"), "a string"));
  CHECK(has(mistake("logcat.isCurrent({})"), "the answer of a scan"));
  CHECK(has(mistake("logcat.setQuickFilter{ level = 'x' }"), "level"));
  CHECK(has(Rig({"logcat.countLinesByTagAndPid()"}).error(), "in a task"));
  CHECK(has(Rig({"logcat.quickFilter()"}).error(), "in a task only"));
  CHECK(has(mistake("plugin.registerLogcatFieldListener{}"), "loads only"));
  const std::string good = listener("");
  CHECK(has(Rig({std::format("{0}\n{0}", good)}).error(), "works once"));
  CHECK(has(Rig({"plugin.registerLogcatFieldListener{ fields = { 'level' }, "
                 "onEdit = print }"})
                .error(),
            "no field \"level\""));
}

TEST_CASE("field listener: the field, its word, and the fields it asked for") {
  Rig rig({listener(R"(
    say(field.name, field.text, field.cursor, field.word.text,
        field.word.from, field.word.to)
  )")});
  rig.type("^702$|acti", 10U);
  rig.type("^702$|acti", 10U);  // the same
  rig.type("^702$|acti", 3U);
  rig.type("1320|", 5U);
  rig.type("x", 1U, QUICK_SLOT_MESSAGE);
  rig.type("", 0U, QUICK_SLOT_TAG);
  CHECK(rig.error().empty());
  CHECK(rig.device.calls == Calls{"shell pid ^702$|acti 11 acti 7 10",
                                  "shell pid ^702$|acti 4 702 2 4",
                                  "shell pid 1320| 6  6 5",
                                  "shell tag  1  1 0"});
}

TEST_CASE("field listener: rows show, and a pick replaces a part") {
  Rig rig({listener(R"(
    local text = field.text
    local shown = field:showSuggestions({
      { heading = "Tags", rows = {
        { text = "ActivityManager", detail = "2 PIDs", marks = { 3, 1 },
          guess = true, onPicked = function(f)
            say("picked", f.text, f.word.text)
            say(tostring(f:replace(f.word.from, f.word.to, "^1320$")))
          end },
        { text = "other", indent = true } } },
    }, { note = "2 of 9" })
    say(tostring(shown))
  )")});
  rig.type("^7$|act");
  const LogFieldRows& rows = rig.host->logFieldRows();
  REQUIRE(rows.groups.size() == 1U);
  CHECK(rows.groups[0].heading == "Tags");
  REQUIRE(rows.groups[0].rows.size() == 2U);
  CHECK(rows.groups[0].rows[0].marks == std::vector<size_t>{0U, 2U});
  CHECK(rows.groups[0].rows[0].guess);
  CHECK(rows.groups[0].rows[1].indent);
  CHECK(rows.note == "2 of 9");
  rig.host->pickLogField(1U);  // has no onPicked
  CHECK_FALSE(rig.host->takeLogFieldEdit().has_value());
  rig.host->pickLogField(0U);
  const auto edit = rig.host->takeLogFieldEdit();
  CHECK(testsupport::Required::of(edit).text == "^7$|^1320$");
  CHECK(testsupport::Required::of(edit).cursor == 10U);
  CHECK_FALSE(rig.host->takeLogFieldEdit().has_value());
  CHECK(rig.device.calls ==
        Calls{"shell true", "shell picked ^7$|act act", "shell true"});
  // Leaving the field takes the rows away.
  rig.host->seeLogField(std::nullopt);
  CHECK(rig.host->logFieldRows().groups.empty());
  CHECK(rig.error().empty());
}

TEST_CASE("field listener: an old field shows and replaces nothing") {
  Rig rig({listener(R"(
    if field.text == "a" then
      field:showSuggestions({ { rows = { { text = "row",
        onPicked = function(f)
          task.sleep(10)
          say("replace", tostring(f:replace(1, 1, "z")))
        end } } } })
      task.spawn(function()
        task.sleep(5)
        say("show", tostring(field:showSuggestions({})))
      end)
      task.sleep(5)
      say("never")
    end
  )")});
  rig.type("a");
  static_cast<void>(rig.host->logFieldRows());
  rig.host->pickLogField(0U);
  rig.host->tick();  // the spawned task starts to sleep
  rig.type("ab");
  // The rows stay until the plugin shows others.
  CHECK(rig.host->logFieldRows().groups.size() == 1U);
  *rig.now += std::chrono::milliseconds(10);
  rig.host->tick();
  CHECK(rig.error().empty());
  // In no order: they are two tasks.
  std::ranges::sort(rig.device.calls);
  CHECK(rig.device.calls == Calls{"shell replace false", "shell show false"});
  CHECK_FALSE(rig.host->takeLogFieldEdit().has_value());
}

TEST_CASE("field listener: a hold ends with the next edit") {
  Rig rig({listener(R"(
    if field.text:find("%a") then field:holdApply() end
    if field.text == "late" then task.sleep(1) field:holdApply() end
  )")});
  CHECK_FALSE(rig.host->holdsLogField());
  rig.type("1a");
  CHECK(rig.host->holdsLogField());
  rig.type("1");
  CHECK_FALSE(rig.host->holdsLogField());
  rig.type("1b");
  rig.host->seeLogField(std::nullopt);
  CHECK_FALSE(rig.host->holdsLogField());
  rig.type("late");
  *rig.now += std::chrono::milliseconds(1);
  rig.host->tick();
  CHECK(has(rig.error(), "before its first wait"));
  // A plugin that failed holds nothing.
  CHECK_FALSE(rig.host->holdsLogField());
}

TEST_CASE("field listener: rows of all plugins, 50 at the most") {
  const std::string many = listener(R"(
    local rows = {}
    for i = 1, 40 do
      rows[i] = { text = plugin.name .. "-" .. i,
        onPicked = function() say(plugin.name, i) end }
    end
    field:showSuggestions({ { rows = rows } }, { note = plugin.name })
  )");
  Rig rig({many, many});
  rig.type("a");
  const LogFieldRows& rows = rig.host->logFieldRows();
  REQUIRE(rows.groups.size() == 2U);
  CHECK(rows.groups[0].rows.size() == 40U);
  CHECK(rows.groups[1].rows.size() == 10U);
  CHECK(rows.note == "p0  p1");
  rig.host->pickLogField(41U);
  rig.host->pickLogField(50U);  // not there
  CHECK(rig.device.calls == Calls{"shell p1 2"});
  // Plugins that load again hear of the field.
  rig.host->reload();
  CHECK(rig.host->logFieldRows().groups.empty());
  rig.type("a");
  CHECK(rig.host->logFieldRows().groups.size() == 2U);
}

TEST_CASE("field listener: mistakes in rows stop the plugin") {
  const auto shown = [](const std::string& i_groups) {
    Rig rig({listener("field:showSuggestions(" + i_groups + ")")});
    rig.type("a");
    return rig.error();
  };
  CHECK(has(shown("5"), "a list of groups"));
  CHECK(has(shown("{ { row = {} } }"), "\"row\""));
  CHECK(has(shown("{ { rows = { { text = '' } } } }"), "needs a \"text\""));
  CHECK(has(shown("{ { rows = { { text = 'a', marks = { 2 } } } } }"),
            "a position in the text"));
  CHECK(has(shown("{ { rows = { { text = 'a', onPicked = 1 } } } }"),
            "must be a function"));
  Rig rig({listener("field:replace(1, 1, 'x')")});
  rig.type("a");
  CHECK(has(rig.error(), "in onPicked only"));
}

}  // namespace iv::plugin
