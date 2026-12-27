#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "LuaTestSupport.h"
#include "iv/plugin/lua/LuaPlugin.h"

namespace iv::plugin {
namespace {

using test::has;
using test::Loaded;

// Finds "ms" wherever it is, with the two bytes before it as a group.
class Matcher final : public LogMatcher {
 public:
  void matches(const std::string_view i_text, const size_t i_from,
               std::vector<LogMatch>& o_matches) const override {
    for (size_t at = i_text.find("ms", i_from + 2U);
         at != std::string_view::npos; at = i_text.find("ms", at + 2U)) {
      o_matches.push_back(
          {{static_cast<uint32_t>(at - 2U), 4U},
           {LogRange{static_cast<uint32_t>(at - 2U), 2U}, std::nullopt}});
    }
  }
};

constexpr std::string_view TEXT = "01-02 03:04:05.006 10 11 I Tag: took 12ms é";

LogLineView line() {
  LogLineView view;
  view.text = TEXT;
  view.time = TEXT.substr(0U, 18U);
  view.pid = 10;
  view.tid = 11;
  view.level = "I";
  view.tag = "Tag";
  view.message = TEXT.substr(TEXT.find("took"));
  view.parts[LOG_FIELD_TAG] = {static_cast<uint32_t>(TEXT.find("Tag")), 3U};
  view.parts[LOG_FIELD_MESSAGE] = {static_cast<uint32_t>(TEXT.find("took")),
                                   static_cast<uint32_t>(view.message.size())};
  return view;
}

LogContext context() {
  LogContext applied;
  LogQuery search;
  search.pattern = "(\\d\\d)ms";
  search.text = "(\\d\\d)ms";
  search.regex = true;
  search.groups = {{0U, 6U}};
  search.matcher = std::make_shared<Matcher>();
  applied.search = search;
  applied.quick.levels = {"I"};
  LogFilterView filter;
  filter.name = "slow";
  filter.kind = "color";
  filter.style = "color";
  filter.color = "red lighter";
  filter.tag = search;
  applied.filters = {filter};
  return applied;
}

// The paints of the plugin's painter, which runs i_body with line and view.
std::vector<LogPaint> paint(Loaded& o_loaded,
                            const LogContext& i_context = context()) {
  std::vector<LogPaint> paints;
  o_loaded.plugin->paintLine(i_context, 1U, line(), LOG_PANEL_SEARCH, paints);
  return paints;
}

std::unique_ptr<Loaded> painter(const std::string& i_body) {
  return test::load("plugin.registerLogcatPainter(function(line, view)\n" +
                    i_body + "\nend)\n");
}

// The text that a paint covers.
std::string covered(const LogPaint& i_paint) {
  return std::string(TEXT.substr(i_paint.range.offset, i_paint.range.length));
}

}  // namespace

TEST_CASE("LuaLogPainter: positions count in the search line or in a field") {
  const auto loaded = painter(R"(
    local s, e = line.text:find("took")
    return {
      { from = s, to = e, color = "red" },
      { field = "tag", color = "blue lighter", style = "highlight" },
      { field = "message", from = 6, to = 999, color = "cyan" },
      { field = "pid", color = "red" },
      { from = 3, to = 2, color = "red" },
      { color = "green darkest" },
    })");
  const std::vector<LogPaint> paints = paint(*loaded);
  REQUIRE(loaded->error().empty());
  REQUIRE(paints.size() == 4U);
  CHECK(covered(paints[0]) == "took");
  CHECK(paints[0].look.style == ui::USER_COLOR_STYLE_TEXT);
  CHECK(covered(paints[1]) == "Tag");
  CHECK(paints[1].look.color ==
        ui::UserColor{ui::USER_HUE_BLUE, ui::USER_SHADE_LIGHTER});
  CHECK(paints[1].look.style == ui::USER_COLOR_STYLE_HIGHLIGHT);
  CHECK(covered(paints[2]) == "12ms é");
  CHECK(paints[3].wholeRow);
}

TEST_CASE("LuaLogPainter: a range takes whole characters") {
  const auto loaded = painter(R"(
    local e = #line.text
    return { { from = e, to = e, color = "red" },
             { from = e - 1, to = e - 1, color = "red" } })");
  const std::vector<LogPaint> paints = paint(*loaded);
  REQUIRE(paints.size() == 2U);
  CHECK(covered(paints[0]) == "é");
  CHECK(covered(paints[1]) == "é");
}

TEST_CASE("LuaLogPainter: the line, the view and the queries") {
  const auto loaded = painter(R"(
    assert(line.time == "01-02 03:04:05.006")
    assert(line.pid == 10 and line.tid == 11 and line.level == "I")
    assert(line.tag == "Tag" and line.message:find("took") == 1)
    assert(view.panel == "search")
    assert(view.quick.levels[1] == "I" and view.quick.tag == nil)
    local f = view.filters[1]
    assert(f.name == "slow" and f.kind == "color" and f.style == "color")
    assert(f.color == "red lighter" and f.tag.find ~= nil)
    local q = view.search
    assert(q.text == "(\\d\\d)ms" and q.regex and not q.ignoreCase)
    assert(q.groups[1].from == 1 and q.groups[1].to == 6)
    local s, e = q:find("12ms 34ms")
    assert(s == 1 and e == 4)
    assert(q:find("12ms 34ms", 2) == 6)
    assert(q:find("12ms", -1) == nil)
    local found = q:matches("12ms 34ms")
    assert(#found == 2 and found[2].from == 6 and found[2].to == 9)
    assert(found[2].groups[1].to == 7 and found[2].groups[2] == false))");
  paint(*loaded);
  CHECK(loaded->error() == "");
}

TEST_CASE("LuaLogPainter: the query painter gets the active search") {
  const auto loaded = test::load(R"(
plugin.registerLogcatQueryPainter(function(search)
  local g = search.groups[1]
  return { { from = g.from, to = g.to, color = "orange" } }
end))");
  std::vector<LogPaint> paints;
  loaded->plugin->paintQuery(context(), 1U, paints);
  REQUIRE(paints.size() == 1U);
  CHECK(paints[0].range == LogRange{0U, 6U});

  paints.clear();
  loaded->plugin->paintQuery(LogContext{}, 2U, paints);
  CHECK(paints.empty());
  CHECK(loaded->error() == "");
}

TEST_CASE("LuaLogPainter: a wrong paint or a slow painter is an error") {
  const auto check = [](const std::string& i_body, const std::string& i_part) {
    const auto loaded = painter(i_body);
    const uint64_t before = loaded->plugin->paintEpoch();
    CHECK(paint(*loaded).empty());
    INFO(loaded->error());
    CHECK(has(loaded->error(), i_part));
    CHECK(loaded->plugin->paintEpoch() > before);
  };
  check("return 1", "a list of paints");
  check("return { 1 }", "a paint must be a table");
  check("return { { color = 'pinkish' } }", "is not a user color");
  check("return { {} }", "\"color\" is missing");
  check("return { { color = 'red', style = 'bold' } }", "the style is");
  check("return { { color = 'red', colour = 1 } }", "unknown field");
  check("return { { color = 'red', from = 1.5 } }", "must be an integer");
  check("return { { color = 'red', field = 'line' } }", "no field");
  check("local t = {} for i = 1, 65 do t[i] = { color = 'red' } end return t",
        "at most 64");
  check("while true do end", "instructions");
  check("task.sleep(1)", "task");
  check("plugin.repaintLogcat()", "only in a task");
}

TEST_CASE("LuaLogPainter: registering is for the load, once") {
  CHECK(has(test::load("plugin.registerLogcatPainter(1)")->error(),
            "needs a function"));
  CHECK(has(test::load("plugin.registerLogcatPainter(print)\n"
                       "plugin.registerLogcatPainter(print)")
                ->error(),
            "works once"));
  const auto later = test::load(
      "task.spawn(function() plugin.registerLogcatPainter(print) end)");
  later->tick();
  CHECK(has(later->error(), "only in the load"));
}

TEST_CASE("LuaLogPainter: a repaint and an option change the epoch") {
  const auto loaded = test::load(R"(
plugin.registerOption{ key = "on", type = "boolean", default = true,
  title = "On" }
task.spawn(function() plugin.repaintLogcat() end))");
  const uint64_t before = loaded->plugin->paintEpoch();
  loaded->tick();
  const uint64_t repainted = loaded->plugin->paintEpoch();
  CHECK(repainted > before);
  REQUIRE(loaded->plugin->setOption("on", false));
  CHECK(loaded->plugin->paintEpoch() > repainted);
  CHECK(loaded->error() == "");
}

}  // namespace iv::plugin
