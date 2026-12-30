// The scans and the quick filter of a window's plugins, over an engine that the
// test plays.
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "PluginTestSupport.h"
#include "WindowFieldSuggester.h"
#include "WindowLogAccess.h"
#include "iv/logcat/core/LogLineReconstructor.h"
#include "support/Required.h"

namespace iv::apps {
namespace {

class FakeEngine final : public logcat::Engine {
 public:
  std::expected<void, logcat::RequestError> post(
      logcat::Request i_request) override {
    if (refuse) {
      return std::unexpected(logcat::RequestError{
          std::nullopt, {base::ERROR_CODE_INVALID_ARGUMENT, "wrong pattern"}});
    }
    posted.push_back(std::move(i_request));
    return {};
  }
  std::vector<logcat::Event> drain() override {
    return std::exchange(events, {});
  }

  std::vector<logcat::Request> posted;
  std::vector<logcat::Event> events;
  bool refuse = false;
};

struct Rig {
  plugin::TempFolder root;
  plugin::RecordingDevice device;
  FakeEngine engine;
  logcat::ScanGate gate{engine};
  logcat::AppState state;
  std::vector<logcat::AppMsg> sent;
  std::unique_ptr<plugin::PluginHost> host;
  std::unique_ptr<WindowLogAccess> access;

  explicit Rig(const std::string& i_script) {
    root.write("p/plugin.toml",
               "name = \"p\"\ntitle = \"P\"\nentry_point = \"main.lua\"\n"
               "files = [\"main.lua\"]\n");
    root.write("p/main.lua",
               "local function say(...) adbDeviceChannel.shell(table.concat("
               "{...}, ' ')) end\n" +
                   i_script);
    // A clock that stands: a task never uses up its time in a frame.
    plugin::Limits limits;
    limits.clock = [] { return plugin::TimePoint(); };
    host = std::make_unique<plugin::PluginHost>(
        std::vector<std::filesystem::path>{root.path()}, limits);
    host->setAdbDeviceChannel(&device.adb());
    access = std::make_unique<WindowLogAccess>(
        gate, *host, [this]() -> const logcat::AppState& { return state; },
        [this](logcat::AppMsg i_msg) { sent.push_back(std::move(i_msg)); });
    REQUIRE_FALSE(host->plugins().front()->error());
  }

  // The load with this number has so many lines.
  struct Load {
    uint64_t run = 0U;
    uint64_t lines = 0U;
  };
  void loaded(const Load& i_load) {
    state.run = i_load.run;
    logcat::LoadProgress progress;
    progress.run = i_load.run;
    progress.lineCount = i_load.lines;
    engine.events = {progress};
    static_cast<void>(gate.drain());
  }
  void answer(logcat::ScanDone i_done) {
    engine.events = {std::move(i_done)};
    static_cast<void>(gate.drain());
    host->tick();
  }
};

using Calls = std::vector<std::string>;

constexpr const char* COUNT = R"(task.spawn(function()
  local tags, reason, message = logcat.countLinesByTagAndTid()
  if not tags then return say(reason, message) end
  say(tags[1].tag, tags[1].ids[1], tostring(tags.cut),
      tostring(logcat.isCurrent(tags)))
end))";

}  // namespace

TEST_CASE("WindowLogAccess: a count goes to the engine, and comes back") {
  Rig rig(COUNT);
  rig.loaded({3U, 20U});
  rig.host->tick();
  REQUIRE(rig.engine.posted.size() == 1U);
  const auto& asked = std::get<logcat::CountLinesByTag>(rig.engine.posted[0]);
  CHECK(asked.id == logcat::TAG_COUNT_ID_TID);
  logcat::ScanDone done;
  done.run = 3U;
  done.ticket = asked.ticket;
  done.lineCount = 20U;
  done.cut = true;
  done.tags = {{"Gps", 9U, {77U}, {9U}}};
  rig.answer(done);
  CHECK(rig.device.calls == Calls{"shell Gps 77 true true"});
}

TEST_CASE("WindowLogAccess: why there is no answer") {
  Rig rig(COUNT);
  SECTION("no line is read") {
    // The app has asked for the next load, and nothing of it has come.
    rig.loaded({3U, 20U});
    rig.state.run = 4U;
    rig.host->tick();
    CHECK(rig.device.calls == Calls{"shell no log "});
  }
  SECTION("the engine refuses") {
    rig.loaded({1U, 5U});
    rig.engine.refuse = true;
    rig.host->tick();
    CHECK(rig.device.calls == Calls{"shell failed wrong pattern"});
  }
  SECTION("the log was replaced") {
    rig.loaded({1U, 5U});
    rig.host->tick();
    logcat::ScanDone done;
    done.ticket =
        std::get<logcat::CountLinesByTag>(rig.engine.posted.at(0U)).ticket;
    done.error = base::Error{base::ERROR_CODE_NOT_FOUND, "replaced"};
    rig.answer(done);
    CHECK(rig.device.calls == Calls{"shell closed replaced"});
  }
  SECTION("the window ends first") {
    rig.loaded({1U, 5U});
    rig.access.reset();
    rig.host->tick();
    CHECK(rig.device.calls == Calls{"shell no log "});
  }
}

TEST_CASE("WindowLogAccess: found lines have the fields of the row") {
  Rig rig(R"(task.spawn(function()
    local l = logcat.findLines{ tag = "Gps", levels = { "W", "E" }, limit = 9 }
    say(l[1].time, l[1].pid, l[1].tid, l[1].level, l[1].tag, l[1].message)
  end))");
  rig.loaded({1U, 5U});
  rig.host->tick();
  const auto& asked = std::get<logcat::FindLines>(rig.engine.posted.at(0U));
  CHECK(asked.limit == 9U);
  CHECK(asked.where.tag == logcat::TextMatch{"Gps", false});
  CHECK(asked.where.levels ==
        ((1U << logcat::LOG_LEVEL_WARNING) | (1U << logcat::LOG_LEVEL_ERROR)));
  logcat::Row row;
  row.line = "12-29 10:00:00.123  12  34 W Gps: lost";
  row.date = {0U, 5U};
  row.clockTime = {6U, 12U};
  row.pid = {20U, 2U};
  row.tid = {24U, 2U};
  row.levelText = {27U, 1U};
  row.tag = {29U, 3U};
  row.message = {34U, 4U};
  logcat::ScanDone done;
  done.run = 1U;
  done.ticket = asked.ticket;
  done.rows = {row};
  rig.answer(done);
  CHECK(rig.device.calls == Calls{"shell 12-29 10:00:00.123 12 34 W Gps lost"});
}

TEST_CASE("WindowLogAccess: the quick filter keeps its case and its levels") {
  Rig rig(R"(task.spawn(function()
    say(logcat.quickFilter().tag)
    logcat.setQuickFilter{ pid = "^7$", tag = "", message = "same" }
  end))");
  logcat::FiltersState& filters = rig.state.filters;
  filters.quick.tag = logcat::TextMatch{"Gps", true};
  filters.quick.message = logcat::TextMatch{"same", true};
  filters.quickMatchCase.at(logcat::QUICK_FIELD_PID) = true;
  rig.host->tick();
  CHECK(rig.device.calls == Calls{"shell Gps"});
  // The change, then the two fields that are new.
  REQUIRE(rig.sent.size() == 3U);
  const auto& edited = std::get<logcat::QuickEdited>(
      std::get<logcat::ToFilters>(rig.sent[0]).msg);
  CHECK(edited.pid == logcat::TextMatch{"^7$", false});
  CHECK_FALSE(edited.tag.has_value());
  CHECK(edited.message == logcat::TextMatch{"same", true});
  CHECK(std::get<logcat::QuickCommitted>(
            std::get<logcat::ToFilters>(rig.sent[1]).msg)
            .field == logcat::QUICK_FIELD_PID);
  CHECK(std::get<logcat::QuickCommitted>(
            std::get<logcat::ToFilters>(rig.sent[2]).msg)
            .field == logcat::QUICK_FIELD_TAG);
}

TEST_CASE("WindowFieldSuggester: the rows, a hold and an edit of a plugin") {
  Rig rig(R"(plugin.registerLogcatFieldListener{ fields = { "tid" },
    onEdit = function(field)
      field:holdApply()
      field:showSuggestions({ { heading = "Tags", rows = { { text = "Gps",
        detail = "1 TID", marks = { 1 }, onPicked = function(f)
          f:replace(1, #f.text, "^7$")
        end } } } }, { note = "all" })
      task.spawn(function() end)
    end })");
  uint32_t wakes = 0U;
  WindowFieldSuggester suggester(*rig.host, [&wakes] { ++wakes; });
  const logcat::FieldText now{logcat::QUICK_FIELD_TID, "gp", 2U};
  suggester.see(now);
  CHECK(wakes == 1U);  // for the spawned task
  CHECK(suggester.isHeld());
  const logcat::FieldRows& rows = suggester.rows();
  REQUIRE(rows.groups.size() == 1U);
  CHECK(rows.groups[0].heading == "Tags");
  CHECK(rows.groups[0].rows.at(0U).detail == "1 TID");
  CHECK(rows.note == "all");
  suggester.pick(0U, now);
  // Not for another text.
  SECTION("the text is the same") {
    const auto edit = suggester.takeEdit(now);
    CHECK(testsupport::Required::of(edit).text == "^7$");
    CHECK(testsupport::Required::of(edit).cursor == 3U);
  }
  SECTION("the user typed more") {
    CHECK_FALSE(
        suggester.takeEdit({logcat::QUICK_FIELD_TID, "gps", 3U}).has_value());
  }
}

}  // namespace iv::apps
