#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <string>
#include <variant>

#include "LuaTestSupport.h"
#include "iv/plugin/lua/LuaPlugin.h"

namespace iv::plugin {
namespace {

using test::has;
using test::Loaded;

// A page "apps" whose build runs i_body, after one line, with the page as
// `page`.
std::string pageScript(const std::string& i_body,
                       const std::string& i_more = {}) {
  return "plugin.registerRailPage{ id = \"apps\", title = \"Apps\", icon = "
         "\"package\", build = function(page)\n" +
         i_body + "\nend" + i_more + " }\n";
}

// Loads the script and shows the page "apps".
std::unique_ptr<Loaded> shown(const std::string& i_script) {
  auto loaded = test::load(i_script);
  REQUIRE(loaded->error().empty());
  loaded->plugin->showPage("apps");
  loaded->tick();
  return loaded;
}

const Component& rootOf(const Loaded& i_loaded) {
  const Component* const root = i_loaded.plugin->pageTree("apps");
  REQUIRE(root != nullptr);
  return *root;
}

const std::string& lastLine(const Loaded& i_loaded) {
  REQUIRE_FALSE(i_loaded.plugin->log().lines().empty());
  return i_loaded.plugin->log().lines().back().text;
}

}  // namespace

TEST_CASE("LuaPages: registerRailPage fills the registry in order") {
  const auto loaded = test::load(pageScript("") + R"(
plugin.registerRailPage{ id = "logs", title = "Logs", icon = "scroll-text",
  build = function(page) end, onShow = function(page) end })");
  REQUIRE(loaded->error().empty());
  const auto& pages = loaded->plugin->registry().railPages;
  REQUIRE(pages.size() == 2U);
  CHECK(pages[0].id == "apps");
  CHECK(pages[0].title == "Apps");
  CHECK_FALSE(pages[0].icon.empty());
  CHECK_FALSE(pages[0].onShow.has_value());
  CHECK(pages[1].id == "logs");
  CHECK(pages[1].onShow.has_value());
}

TEST_CASE("LuaPages: a wrong rail page fails the load") {
  const auto check = [](const std::string& i_script,
                        const std::string& i_error) {
    const auto loaded = test::load(i_script);
    INFO(loaded->error());
    CHECK(has(loaded->error(), i_error));
  };
  check(pageScript("") + pageScript(""), "\"apps\" is there twice");
  check(R"(plugin.registerRailPage{ id = "a.b", title = "A", icon = "package",
  build = function() end })",
        "the id \"a.b\" must be");
  check(R"(plugin.registerRailPage{ id = "a", icon = "package",
  build = function() end })",
        "a page needs a title");
  check(R"(plugin.registerRailPage{ id = "a", title = "A", icon = "nope",
  build = function() end })",
        "unknown icon \"nope\"");
  check(R"(plugin.registerRailPage{ id = "a", title = "A", icon = "package" })",
        "build must be a function");
  check(R"(plugin.registerRailPage{ id = "a", title = "A", icon = "package",
  build = function() end, size = 3 })",
        "unknown field \"size\"");
  const auto late = test::load(R"(task.spawn(function()
  plugin.registerRailPage{ id = "a", title = "A", icon = "package",
    build = function() end }
end))");
  late->tick();
  CHECK(has(late->error(), "works while the plugin loads only"));
}

TEST_CASE("LuaPages: build runs at the first show only, then onShow") {
  const auto loaded = test::load(pageScript(R"(
  print("build " .. page.id .. " " .. tostring(page:isShown()))
  page:add(ui.Text{ text = "hello" }))",
                                            R"(, onShow = function(page)
  print("show") end, onHide = function(page) print("hide") end)"));
  REQUIRE(loaded->error().empty());
  CHECK(loaded->plugin->pageTree("apps") == nullptr);
  loaded->plugin->showPage("apps");
  loaded->tick();
  CHECK(loaded->plugin->isShown("apps"));
  CHECK(lastLine(*loaded) == "show");
  REQUIRE(rootOf(*loaded).children.size() == 1U);
  CHECK(std::get<Text>(rootOf(*loaded).children[0]->node).text == "hello");
  loaded->plugin->hidePage("apps");
  loaded->tick();
  CHECK_FALSE(loaded->plugin->isShown("apps"));
  CHECK(lastLine(*loaded) == "hide");
  loaded->plugin->showPage("apps");
  loaded->tick();
  // Not built again.
  CHECK(rootOf(*loaded).children.size() == 1U);
  size_t builds = 0U;
  for (const auto& line : loaded->plugin->log().lines()) {
    builds += has(line.text, "build apps true") ? 1U : 0U;
  }
  CHECK(builds == 1U);
}

TEST_CASE("LuaPages: the flow kinds take their fields") {
  const auto loaded = shown(pageScript(R"(
  page:add(ui.Column{ gap = 4,
    ui.Text{ text = "t", size = "title", mono = true, color = "red" },
    ui.Button{ text = "Go", icon = "play", kind = "main", tooltip = "Run" },
    ui.Row{ align = "end", ui.Checkbox{ text = "c", value = true },
            ui.Switch{ text = "s" }, ui.Spacer{ grow = true } },
    ui.TextField{ value = "x", placeholder = "name", width = 120 },
    ui.Dropdown{ choices = { "a", { value = "b", label = "Bee" } }, value = "b" },
    ui.SegmentedControl{ choices = { "one", "two" } },
    ui.Progress{ value = 2 },
    ui.Divider{},
    ui.Section{ title = "S", ui.ListRow{ text = "row", detail = "d",
      ui.Button{ text = "x" } } },
    ui.Tabs{ value = 2, { title = "A", content = ui.Text{ text = "a" } },
      { title = "B", content = ui.Text{ text = "b" } } },
    ui.Slider{ min = 0, max = 10, step = 1, value = 3, enabled = false },
  }))"));
  INFO(loaded->error());
  REQUIRE(loaded->error().empty());
  const Component& column = *rootOf(*loaded).children.at(0);
  CHECK(std::get<Column>(column.node).gap == 4.0F);
  const auto& kids = column.children;
  REQUIRE(kids.size() == 11U);
  const auto& text = std::get<Text>(kids[0]->node);
  CHECK(text.size == TEXT_SIZE_TITLE);
  CHECK(text.mono);
  CHECK(text.color == PAINT_COLOR_RED);
  CHECK(std::get<Button>(kids[1]->node).look == BUTTON_LOOK_MAIN);
  CHECK(kids[1]->common.tooltip == "Run");
  CHECK(std::get<Row>(kids[2]->node).align == ROW_ALIGN_END);
  CHECK(std::get<Checkbox>(kids[2]->children[0]->node).value);
  CHECK(kids[2]->children[2]->common.grow);
  CHECK(kids[3]->common.width == 120.0F);
  CHECK(std::get<Dropdown>(kids[4]->node).value == "b");
  CHECK(std::get<Dropdown>(kids[4]->node).choices[1].label == "Bee");
  CHECK(std::get<SegmentedControl>(kids[5]->node).value == "one");
  CHECK(std::get<Progress>(kids[6]->node).value == 1.0);
  CHECK(kids[8]->children[0]->children.size() == 1U);
  CHECK(std::get<Tabs>(kids[9]->node).titles ==
        std::vector<std::string>{"A", "B"});
  CHECK(std::get<Tabs>(kids[9]->node).value == 1U);
  CHECK_FALSE(kids[10]->common.enabled);
}

TEST_CASE("LuaPages: wrong fields of components are errors") {
  const auto check = [](const std::string& i_body, const std::string& i_error) {
    const auto loaded = shown(pageScript(i_body));
    INFO(loaded->error());
    CHECK(has(loaded->error(), i_error));
  };
  check("ui.Text{ text = 1 }", "\"text\" must be a string");
  check("ui.Text{ size = \"huge\" }", "\"huge\" is not normal");
  check("ui.Text{ color = \"plaid\" }", "unknown color \"plaid\"");
  check("ui.Button{}", "Button needs a text or an icon");
  check("ui.Button{ text = \"a\", kind = \"danger\" }",
        "\"danger\" is not normal or main");
  check("ui.Dropdown{ choices = {} }", "from 1 to 1000 choices");
  check("ui.Dropdown{ choices = { \"a\", \"a\" } }", "\"a\" is there twice");
  check("ui.Dropdown{ choices = { \"a\" }, value = \"z\" }",
        "\"z\" is not one of the choices");
  check("ui.Column{ gap = -1 }", "\"gap\" is a number from 0");
  check("ui.Row{ align = \"left\" }", "\"left\" is not start");
  check("ui.Tabs{ { title = \"A\" } }", "a tab needs a content");
  check("ui.Column{ ui.IconButton{ icon = \"play\" } }",
        "IconButton works in a card only, for now");
  check("ui.Checkbox{ value = 1 }", "\"value\" must be true or false");
}

TEST_CASE("LuaPages: the value API keeps what fits and calls no handler") {
  const auto loaded = shown(pageScript(R"(
  local d = ui.Dropdown{ choices = { "a", "b" }, onChanged = function()
    print("changed") end }
  local t = ui.Tabs{ { title = "A", content = ui.Text{} },
    { title = "B", content = ui.Text{} } }
  local p = ui.Progress{}
  local s = ui.Slider{ min = 0, max = 10, step = 2 }
  local f = ui.TextField{}
  print(d:setValue("b"), d:getValue(), t:setValue(2), t:getValue(),
    tostring(p:getValue()), p:setValue(0.5), s:setValue(5), f:setValue("hi"),
    ui.Switch{}:setValue(true))
  d:setChoices({ "x", "y" })
  print(d:getValue())
  print(pcall(d.setValue, d, "q"))
  print(pcall(t.setValue, t, 3))
  print(pcall(ui.Text{}.getValue, ui.Text{})))"));
  INFO(loaded->error());
  REQUIRE(loaded->error().empty());
  const auto& lines = loaded->plugin->log().lines();
  REQUIRE(lines.size() >= 5U);
  const size_t first = lines.size() - 5U;
  CHECK(lines[first].text == "b\tb\t2\t2\tnil\t0.5\t6\thi\ttrue");
  CHECK(lines[first + 1].text == "x");
  CHECK(has(lines[first + 2].text, "\"q\" is not one of the choices"));
  CHECK(has(lines[first + 3].text, "the value is a tab, from 1 to 2"));
  CHECK(has(lines[first + 4].text, "Text has no method getValue"));
}

TEST_CASE("LuaPages: a component has one place and one userdata") {
  const auto loaded = shown(pageScript(R"(
  local text = ui.Text{ text = "a" }
  local column = ui.Column{ text }
  print(text:parent() == column, tostring(column:parent()))
  print(pcall(page.add, page, text))
  column:remove(text)
  print(tostring(text:parent()))
  page:add(text)
  print(tostring(text:parent()), #page:children(), page:children()[1] == text)
  local outer = ui.Column{}
  local inner = ui.Column{}
  outer:add(inner)
  print(pcall(inner.add, inner, outer))
  page:clear()
  print(#page:children())
  page:add(column)
  page:insert(1, text)
  print(page:children()[1] == text, page:children()[2] == column))"));
  INFO(loaded->error());
  REQUIRE(loaded->error().empty());
  const auto& lines = loaded->plugin->log().lines();
  REQUIRE(lines.size() >= 7U);
  const size_t first = lines.size() - 7U;
  CHECK(lines[first].text == "true\tnil");
  CHECK(has(lines[first + 1].text, "this component is in a place already"));
  CHECK(lines[first + 2].text == "nil");
  // A child of a page has no parent.
  CHECK(lines[first + 3].text == "nil\t1\ttrue");
  CHECK(has(lines[first + 4].text, "a component cannot hold itself"));
  CHECK(lines[first + 5].text == "0");
  CHECK(lines[first + 6].text == "true\ttrue");
}

TEST_CASE("LuaPages: a page and a card take their own kinds") {
  const auto page = shown(pageScript(R"(
  print(pcall(page.add, page, ui.GridLayout{ rows = 1, cols = 1 })))"));
  CHECK(has(lastLine(*page), "GridLayout works in a card only, for now"));
  const auto card = test::load(test::card(R"(
  print(pcall(card.add, card, ui.Text{ text = "a" }))
  local grid = ui.GridLayout{ rows = 1, cols = 1 }
  print(pcall(grid.at, grid, 1, 1, ui.Switch{}))
  card:add(ui.Slider{ min = 0, max = 1, step = 1 }))"));
  card->tick();
  INFO(card->error());
  REQUIRE(card->error().empty());
  const auto& lines = card->plugin->log().lines();
  REQUIRE(lines.size() >= 2U);
  CHECK(has(lines[lines.size() - 2].text, "Text works on a page only"));
  CHECK(has(lines.back().text, "Switch works on a page only"));
  CHECK(card->column().cells.size() == 1U);
}

TEST_CASE("LuaPages: an event runs its handler with the value") {
  const auto loaded = shown(pageScript(R"(
  page:add(ui.Button{ text = "Go", onPressed = function() print("pressed") end,
    onReleased = function() print("released") end })
  page:add(ui.Switch{ onChanged = function(on) print("switch", on) end })
  page:add(ui.TextField{ onChanged = function(t) print("text", t) end,
    onEdit = function(t) print("edit", t) end })
  page:add(ui.Tabs{ onChanged = function(tab) print("tab", tab) end,
    { title = "A", content = ui.Text{} } })
  page:add(ui.Text{ text = "no handler" })
  page:add(ui.ListRow{ prefix = "    7", text = "row",
    onDoublePressed = function() print("double") end }))"));
  REQUIRE(loaded->error().empty());
  const auto& kids = rootOf(*loaded).children;
  REQUIRE(kids.size() == 6U);
  CHECK(std::get<ListRow>(kids[5]->node).prefix == "    7");
  const auto run = [&](const size_t i_index, const ComponentEventKind i_kind,
                       ComponentValue i_value) {
    loaded->plugin->handle({.component = kids[i_index],
                            .kind = i_kind,
                            .value = std::move(i_value)});
    loaded->tick();
    return lastLine(*loaded);
  };
  CHECK(run(0, COMPONENT_EVENT_KIND_PRESSED, {}) == "pressed");
  CHECK(run(0, COMPONENT_EVENT_KIND_RELEASED, {}) == "released");
  CHECK(run(1, COMPONENT_EVENT_KIND_CHANGED, true) == "switch\ttrue");
  CHECK(run(2, COMPONENT_EVENT_KIND_CHANGED, std::string("hi")) == "text\thi");
  CHECK(run(2, COMPONENT_EVENT_KIND_EDITED, std::string("h")) == "edit\th");
  CHECK(run(3, COMPONENT_EVENT_KIND_CHANGED, int64_t{1}) == "tab\t1");
  CHECK(run(4, COMPONENT_EVENT_KIND_PRESSED, {}) == "tab\t1");
  CHECK(run(5, COMPONENT_EVENT_KIND_PRESSED, {}) == "tab\t1");
  CHECK(run(5, COMPONENT_EVENT_KIND_DOUBLE_PRESSED, {}) == "double");
}

TEST_CASE("LuaPages: a logcat panel builds once, and hears of each open") {
  const auto loaded = test::load(R"(plugin.registerLogcatPanel{
  build = function(panel)
    print("build " .. tostring(panel.id) .. " " .. tostring(panel:isShown()))
    panel:add(ui.Text{ text = "hello" })
  end,
  onOpen = function(panel)
    print("open " .. #panel:children())
    task.sleep(0)
    print("shown " .. tostring(panel:isShown()))
  end })");
  REQUIRE(loaded->error().empty());
  LuaPlugin& plugin = *loaded->plugin;
  CHECK(plugin.registry().logcatPanel.has_value());
  CHECK(plugin.logcatPanelTree() == nullptr);
  plugin.openLogcatPanel();
  plugin.openLogcatPanel();  // it is open
  loaded->tick();
  plugin.closeLogcatPanel();
  plugin.openLogcatPanel();
  plugin.closeLogcatPanel();
  loaded->tick();
  REQUIRE(plugin.logcatPanelTree() != nullptr);
  CHECK(plugin.logcatPanelTree()->children.size() == 1U);
  std::vector<std::string> said;
  for (const auto& line : plugin.log().lines()) {
    if (has(line.text, "build ") || has(line.text, "open ") ||
        has(line.text, "shown ")) {
      said.push_back(line.text);
    }
  }
  CHECK(said == std::vector<std::string>{"build nil true", "open 1",
                                         "shown true", "open 1",
                                         "shown false"});
  CHECK(loaded->error().empty());
}

TEST_CASE("LuaPages: a wrong logcat panel fails the load") {
  const auto error = [](const std::string& i_script) {
    return test::load(i_script)->error();
  };
  const std::string good =
      "plugin.registerLogcatPanel{ build = function() end }\n";
  CHECK(has(error(good + good), "works once in a plugin"));
  CHECK(has(error("plugin.registerLogcatPanel{}"), "build must be a function"));
  CHECK(has(error("plugin.registerLogcatPanel{ build = print, title = 'x' }"),
            "unknown field \"title\""));
}

TEST_CASE("LuaPages: a plugin asks for one of its pages") {
  const auto loaded = test::load(pageScript("") + R"(
plugin.registerRailPage{ id = "logs", title = "Logs", icon = "scroll-text",
  build = function(page) end }
plugin.onStart(function()
  plugin.showRailPage("apps")
  plugin.showRailPage("logs")
  task.sleep(0)
  print(pcall(plugin.showRailPage, "none"))
  plugin.showRailPage("apps")
  error("wrong")
end))");
  REQUIRE(loaded->error().empty());
  CHECK_FALSE(loaded->plugin->takeWantedPage());
  loaded->tick();
  CHECK(loaded->plugin->takeWantedPage() == "logs");
  CHECK_FALSE(loaded->plugin->takeWantedPage());
  // It fails in the same turn: the page that it wanted is dropped.
  loaded->tick();
  CHECK(has(loaded->error(), "wrong"));
  CHECK_FALSE(loaded->plugin->takeWantedPage());
  bool told = false;
  for (const auto& line : loaded->plugin->log().lines()) {
    told = told || has(line.text, "no page has the id \"none\"");
  }
  CHECK(told);
}

TEST_CASE("LuaPages: showRailPage works in a task only") {
  const auto loaded =
      test::load(pageScript("") + "plugin.showRailPage(\"apps\")\n");
  CHECK(has(loaded->error(), "plugin.showRailPage"));
}

}  // namespace iv::plugin
