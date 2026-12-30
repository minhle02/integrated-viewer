// The PID finder that ships with the apps, on a log of a few lines.
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "FakeLog.h"
#include "PluginTestSupport.h"
#include "iv/plugin/host/PluginHost.h"

namespace iv::plugin {
namespace {

using Names = std::vector<std::string>;

// A copy of the plugin alone, and the clock that the test moves.
struct Rig {
  TempFolder root;
  test::FakeLog log;
  std::shared_ptr<TimePoint> now = std::make_shared<TimePoint>();
  std::unique_ptr<PluginHost> host;
  std::string text;

  Rig() {
    std::filesystem::copy(
        std::filesystem::path(IV_ASSET_DIR) / "plugins" / "pid-finder",
        root.path() / "pid-finder", std::filesystem::copy_options::recursive);
    Limits limits;
    limits.clock = [now = now] { return *now; };
    host = std::make_unique<PluginHost>(
        std::vector<std::filesystem::path>{root.path()}, limits);
    host->setLogAccess(&log);
    REQUIRE(host->plugins().size() == 1U);
    CHECK(error().empty());
  }

  std::string error() const {
    const auto& found = host->plugins().front()->error();
    return found ? found->message : std::string();
  }
  // The lines of the examples of the design.
  void fill() {
    for (int32_t count = 0; count < 3; ++count) {
      log.add(1320, 1330, "ActivityManager", "idle");
    }
    log.add(2201, 2202, "ActivityManager", "idle");
    log.add(702, 702, "SurfaceFlinger", "frame");
    start(6120, "com.example.browser");
    start(6188, "com.example.browser:remote");
    start(4410, "com.example.media");
    log.add(6188, 6190, "chromium", "x");
  }
  void start(const int64_t i_pid, const std::string& i_process) {
    log.add(1320, 1330, "ActivityManager",
            "Start proc " + std::to_string(i_pid) + ":" + i_process +
                "/u0a7 for service");
  }
  void type(const std::string& i_text,
            const std::optional<size_t> i_cursor = std::nullopt,
            const QuickSlot i_slot = QUICK_SLOT_PID) {
    text = i_text;
    host->seeLogField(
        LogFieldText{i_slot, i_text, i_cursor.value_or(i_text.size())});
  }
  // Frames, until the plugin asks no more.
  void settle() {
    for (int32_t frame = 0; frame < 6; ++frame) {
      host->tick();
      log.answer(*host);
    }
    host->tick();
    CHECK(error().empty());
  }
  // Each row as "text: detail", in the order of the drop-down.
  Names rows() const {
    Names made;
    for (const LogFieldGroup& group : host->logFieldRows().groups) {
      for (const LogFieldRow& row : group.rows) {
        made.push_back((row.indent ? "- " : "") + row.text + ": " + row.detail);
      }
    }
    return made;
  }
  std::string note() const { return host->logFieldRows().note; }
  // The text after a pick of this row.
  std::string pick(const size_t i_row) {
    // The window reads the rows in each frame, and a pick counts in those.
    static_cast<void>(host->logFieldRows());
    host->pickLogField(i_row);
    const auto edit = host->takeLogFieldEdit();
    return edit ? edit->text : "none";
  }
};

}  // namespace

TEST_CASE("PID finder: a tag gives its PIDs, as whole numbers") {
  Rig rig;
  rig.fill();
  rig.type("surface");
  CHECK(rig.note() == "Reading the log…");
  rig.settle();
  CHECK(rig.rows() == Names{"SurfaceFlinger: 1 PID · 1 line"});
  CHECK(rig.note().empty());
  CHECK(rig.pick(0U) == "^702$");
  // The names are known: the next key needs no scan.
  const size_t scans = rig.log.asked.size();
  rig.type("activitymanager");
  CHECK(rig.rows() == Names{"ActivityManager: 2 PIDs · 7 lines",
                            "- 1320: 6 lines", "- 2201: 1 line"});
  CHECK(rig.pick(0U) == "^1320$|^2201$");
  CHECK(rig.pick(2U) == "^2201$");
  rig.settle();
  CHECK(rig.log.asked.size() == scans);
}

TEST_CASE("PID finder: a package gives the PIDs of all its processes") {
  Rig rig;
  rig.fill();
  rig.start(7001, "com.example.media");  // again
  rig.start(4410, "com.example.media");  // the same number
  rig.type("com.example.");
  rig.settle();
  const LogFieldRows& rows = rig.host->logFieldRows();
  REQUIRE(rows.groups.size() == 1U);
  CHECK(rows.groups[0].heading ==
        "Packages, from \"Start proc\" lines (a guess)");
  CHECK(rig.rows() ==
        Names{"com.example.browser: 2 PIDs", "com.example.media: 2 PIDs"});
  CHECK(rig.pick(0U) == "^6120$|^6188$");
  CHECK(rig.pick(1U) == "^4410$|^7001$");
  rig.type("com.example.browser");
  CHECK(rig.rows() == Names{"com.example.browser: 2 PIDs", "- 6120: 0 lines",
                            "- 6188: 1 line"});
}

TEST_CASE("PID finder: the TID field finds tags only") {
  Rig rig;
  rig.fill();
  rig.type("com.example", std::nullopt, QUICK_SLOT_TID);
  rig.settle();
  CHECK(rig.rows().empty());
  CHECK(rig.note() == "No tag matches");
  rig.type("chrom", std::nullopt, QUICK_SLOT_TID);
  CHECK(rig.rows() == Names{"chromium: 1 TID · 1 line"});
  CHECK(rig.pick(0U) == "^6190$");
  CHECK(rig.log.asked.size() == 1U);
}

TEST_CASE("PID finder: only the word at the cursor changes") {
  Rig rig;
  rig.fill();
  const auto picked = [&rig](const std::string& i_text, const size_t i_cursor) {
    rig.type(i_text, i_cursor);
    rig.settle();
    return rig.pick(0U);
  };
  CHECK(picked("^702$|chrom", 11U) == "^702$|^6188$");
  CHECK(picked("^702$|chrom|^5$", 8U) == "^702$|^6188$|^5$");
  CHECK(picked("(chrom|5)", 3U) == "(^6188$|5)");
  CHECK(picked("^chrom$", 3U) == "^6188$");
  CHECK(picked("5|^chrom", 8U) == "5|^6188$");
}

TEST_CASE("PID finder: which texts it holds") {
  Rig rig;
  rig.fill();
  for (const char* const text :
       {"act", "1320|", "|1320", "1||2", "(|1)", "(1|)", "^1$|a"}) {
    INFO(text);
    rig.type(text);
    CHECK(rig.host->holdsLogField());
  }
  for (const char* const text : {"", "1320", "^1320$|^2201$", "(1|2)"}) {
    INFO(text);
    rig.type(text);
    CHECK_FALSE(rig.host->holdsLogField());
  }
  CHECK(rig.error().empty());
}

TEST_CASE("PID finder: the note says what to do, and what is missing") {
  Rig rig;
  SECTION("nothing is typed, and nothing is read") {
    rig.type("");
    CHECK(rig.note() == "Type a tag or a package to find its PIDs");
    rig.type("", 0U, QUICK_SLOT_TID);
    CHECK(rig.note() == "Type a tag to find its TIDs");
    rig.type("1320");
    CHECK(rig.note().empty());
    rig.settle();
    CHECK(rig.log.asked.empty());
  }
  SECTION("there is no log, then there is one") {
    rig.log.refusal = LogScanFailure{"no log", ""};
    rig.type("chrom");
    rig.settle();
    CHECK(rig.note() == "There is no log to read yet");
    rig.log.refusal.reset();
    rig.fill();
    rig.type("chromi");
    rig.settle();
    CHECK(rig.rows().at(0U) == "chromium: 1 PID · 1 line");
  }
  SECTION("a scan fails") {
    rig.log.failure = LogScanFailure{"failed", "disk"};
    rig.type("chrom");
    rig.settle();
    CHECK(rig.note() == "The log cannot be read: disk");
  }
  SECTION("another log opens during the scan") {
    rig.fill();
    rig.log.failure = LogScanFailure{"closed", ""};
    rig.type("chrom");
    rig.host->tick();
    rig.log.answer(*rig.host);
    rig.log.failure.reset();
    rig.settle();
    CHECK(rig.rows() == Names{"chromium: 1 PID · 1 line"});
  }
  SECTION("more names than rows, and lines that are missing") {
    for (int32_t name = 0; name < 134; ++name) {
      rig.log.add(name, name, "Name" + std::to_string(name), "x");
    }
    rig.log.cut = true;
    rig.type("name");
    rig.settle();
    CHECK(rig.rows().size() == 20U);
    CHECK(rig.note() ==
          "20 of 134 match. Type more to narrow. Only the first 10,000 starts "
          "of processes are known.");
    rig.type("nothing like it");
    CHECK(rig.note().starts_with("No tag or package matches"));
  }
}

TEST_CASE("PID finder: tags and packages share the rows") {
  Rig rig;
  for (int32_t name = 0; name < 30; ++name) {
    rig.log.add(name, name, "foo" + std::to_string(name), "x");
    rig.start(100 + name, "com.foo" + std::to_string(name));
  }
  rig.type("foo");
  rig.settle();
  const LogFieldRows& rows = rig.host->logFieldRows();
  REQUIRE(rows.groups.size() == 2U);
  CHECK(rows.groups[0].rows.size() == 10U);
  CHECK(rows.groups[1].rows.size() == 10U);
  CHECK(rig.note() == "20 of 60 match. Type more to narrow.");
}

TEST_CASE(
    "PID finder: the full name is first, and a typing mistake is a guess") {
  Rig rig;
  for (int32_t count = 0; count < 5; ++count) {
    rig.log.add(1, 1, "WindowManager", "x");
  }
  rig.log.add(2, 2, "Window", "x");
  rig.type("window");
  rig.settle();
  CHECK(rig.rows() ==
        Names{"Window: 1 PID · 1 line", "WindowManager: 1 PID · 5 lines"});
  rig.type("WindwoManager");
  const LogFieldRows& rows = rig.host->logFieldRows();
  REQUIRE(rows.groups.size() == 1U);
  CHECK(rows.groups[0].rows.front().text == "WindowManager");
  CHECK(rows.groups[0].rows.front().guess);
}

TEST_CASE("PID finder: a log that changed is read again, but not at each key") {
  Rig rig;
  rig.fill();
  rig.type("chrom");
  rig.settle();
  const size_t scans = rig.log.asked.size();
  rig.log.run = 2U;
  rig.log.lines.clear();
  rig.log.add(9, 9, "chromium", "x");
  // The names from before show until the new ones are there.
  rig.type("chromi");
  rig.settle();
  rig.type("chromiu");
  rig.settle();
  CHECK(rig.log.asked.size() == scans);
  *rig.now += std::chrono::seconds(5);
  rig.settle();
  CHECK(rig.log.asked.size() == scans + 2U);
  CHECK(rig.pick(0U) == "^9$");
}

namespace {

// What the panel lists, as "prefix text: detail", with the header first.
Names panelRows(const Rig& i_rig) {
  Names made;
  const Component* const tree =
      i_rig.host->plugins().front()->logcatPanelTree();
  REQUIRE(tree != nullptr);
  REQUIRE(tree->children.size() == 3U);
  for (const auto& child : tree->children[2]->children) {
    const auto& row = std::get<ListRow>(child->node);
    made.push_back(row.prefix + " " + row.text + ": " + row.detail);
  }
  return made;
}

}  // namespace

TEST_CASE("PID finder: the panel lists processes, and a double click filters") {
  Rig rig;
  LuaPlugin& plugin = *rig.host->plugins().front();
  rig.log.refusal = LogScanFailure{"no log", ""};
  plugin.openLogcatPanel();
  rig.settle();
  CHECK(panelRows(rig).empty());
  // The log comes later: it is read by itself.
  rig.log.refusal.reset();
  rig.fill();
  *rig.now += std::chrono::seconds(1);
  rig.settle();
  CHECK(panelRows(rig) ==
        Names{"  PID Package, or top tag: Lines",
              " 1320 tag: ActivityManager: 6", "  702 tag: SurfaceFlinger: 1",
              " 2201 tag: ActivityManager: 1", " 6188 com.example.browser: 1"});
  const auto press = [&](const size_t i_row, const ComponentEventKind i_kind) {
    const auto& row =
        plugin.logcatPanelTree()->children.at(2U)->children.at(i_row);
    plugin.handle({.component = row, .kind = i_kind, .value = {}});
    rig.settle();
    return rig.log.quick.at(QUICK_SLOT_PID).value_or("none");
  };
  CHECK(press(2U, COMPONENT_EVENT_KIND_PRESSED) == "none");
  CHECK(press(2U, COMPONENT_EVENT_KIND_DOUBLE_PRESSED) == "^702$");
  CHECK(press(1U, COMPONENT_EVENT_KIND_DOUBLE_PRESSED) == "^702$|^1320$");
  // It is there already.
  CHECK(press(2U, COMPONENT_EVENT_KIND_DOUBLE_PRESSED) == "^702$|^1320$");
  // The log grew: it is read again after a pause.
  rig.log.add(9, 9, "New", "x");
  const size_t scans = rig.log.asked.size();
  *rig.now += std::chrono::seconds(4);
  rig.settle();
  CHECK(rig.log.asked.size() == scans);
  *rig.now += std::chrono::seconds(1);
  rig.settle();
  CHECK(panelRows(rig).size() == 6U);
  // With no new line, there is no read.
  const size_t now = rig.log.asked.size();
  *rig.now += std::chrono::seconds(9);
  rig.settle();
  CHECK(rig.log.asked.size() == now);
  // A closed panel looks at the log no more.
  plugin.closeLogcatPanel();
  *rig.now += std::chrono::seconds(1);
  rig.settle();
  CHECK_FALSE(rig.host->nextWake().has_value());
}

TEST_CASE("PID finder: the panel searches all processes") {
  Rig rig;
  rig.fill();
  for (int32_t extra = 0; extra < 30; ++extra) {
    rig.log.add(9000 + extra, 1, "Filler", "x");
    rig.log.add(9000 + extra, 1, "Filler", "x");
  }
  LuaPlugin& plugin = *rig.host->plugins().front();
  plugin.openLogcatPanel();
  rig.settle();
  const std::string header = "  PID Package, or top tag: Lines";
  const auto note = [&plugin] {
    return std::get<Text>(plugin.logcatPanelTree()->children.at(1U)->node).text;
  };
  const auto send = [&](const std::string& i_text) {
    const auto& field =
        plugin.logcatPanelTree()->children.at(0U)->children.at(0U);
    plugin.handle({.component = field,
                   .kind = COMPONENT_EVENT_KIND_EDITED,
                   .value = i_text});
  };
  const auto search = [&](const std::string& i_text) {
    send(i_text);
    rig.settle();
    return panelRows(rig);
  };
  CHECK(panelRows(rig).size() == 21U);
  CHECK(note().ends_with("The list shows 20 of 34."));
  // Not in the list before.
  CHECK(search("browser") == Names{header, " 6188 com.example.browser: 1"});
  CHECK(search("  surface ") == Names{header, "  702 tag: SurfaceFlinger: 1"});
  // Digits are a part of a PID.
  CHECK(search("20") == Names{header, " 1320 tag: ActivityManager: 6",
                              " 9020 tag: Filler: 2",
                              " 2201 tag: ActivityManager: 1"});
  CHECK(search("SurfaecFlinger") ==
        Names{header, "  702 tag: SurfaceFlinger: 1"});
  CHECK(note().starts_with("No exact match. Did you mean"));
  CHECK(search("nothing like it").empty());
  CHECK(note() == "No process matches");
  // Keys faster than the tasks: the last one counts.
  send("surface");
  send("browser");
  rig.settle();
  CHECK(panelRows(rig) == Names{header, " 6188 com.example.browser: 1"});
  // The search stays when the log grows.
  rig.log.add(6188, 6190, "chromium", "y");
  *rig.now += std::chrono::seconds(6);
  rig.settle();
  CHECK(panelRows(rig) == Names{header, " 6188 com.example.browser: 2"});
  CHECK(search("").size() == 21U);
}

TEST_CASE("PID finder: a very large log stays in the memory of a plugin") {
  Rig rig;
  // As many pairs, and as many starts, as one scan gives.
  const auto fill = [&rig](const uint32_t i_tags, const uint32_t i_idsOfEach) {
    std::vector<LogTagCount> tags;
    tags.reserve(i_tags);
    for (uint32_t tag = 0U; tag < i_tags; ++tag) {
      tags.push_back({.tag = "SomeServiceOfTheSystem" + std::to_string(tag),
                      .lines = i_idsOfEach,
                      .ids = std::vector<uint32_t>(i_idsOfEach, tag),
                      .idLines = std::vector<uint64_t>(i_idsOfEach, 1U)});
    }
    rig.log.tagCounts = std::move(tags);
  };
  for (int64_t line = 0; line < 10000; ++line) {
    rig.start(line, "com.example.application" + std::to_string(line % 800));
  }
  SECTION("5,000 tags") { fill(5000U, 10U); }
  SECTION("50,000 tags") { fill(50000U, 1U); }
  rig.type("service");
  rig.settle();
  CHECK(rig.rows().size() == 20U);
  // Once more, with the names from before still there, and for the TIDs.
  rig.start(1, "com.example.last");
  *rig.now += std::chrono::seconds(5);
  rig.type("services");
  rig.settle();
  CHECK(rig.rows().size() == 20U);
  rig.type("service", std::nullopt, QUICK_SLOT_TID);
  rig.settle();
  CHECK(rig.rows().size() == 20U);
}

}  // namespace iv::plugin
