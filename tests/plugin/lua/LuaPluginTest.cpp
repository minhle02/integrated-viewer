#include <catch2/catch_test_macros.hpp>
#include <string>
#include <vector>

#include "LuaTestSupport.h"
#include "iv/plugin/lua/LuaPlugin.h"
#include "support/Required.h"

namespace iv::plugin {
namespace {

using test::has;
using test::Loaded;

// A manifest with panel.lua as its entry point, and the other files.
Manifest manifestOf(std::vector<std::string> i_more = {}) {
  Manifest manifest;
  manifest.name = "test";
  manifest.title = "Test";
  manifest.entryPoint = "panel.lua";
  manifest.files = {"panel.lua"};
  for (std::string& file : i_more) {
    manifest.files.push_back(std::move(file));
  }
  return manifest;
}

// A plugin whose card holds what i_body adds, with the first mirror running.
// A line of i_body is one more in panel.lua: see test::card.
std::unique_ptr<Loaded> load(const std::string& i_body,
                             const Limits& i_limits = {}) {
  return test::load(test::card(i_body), i_limits);
}

// A plugin of only i_script, with no card.
std::unique_ptr<Loaded> loadScript(const std::string& i_script,
                                   const Limits& i_limits = {}) {
  return test::load(i_script, i_limits);
}

std::string errorOf(const LuaPlugin& i_plugin) {
  return i_plugin.error() ? i_plugin.error()->message : std::string();
}

// The cells of the first mirror's card.
const GridLayout& columnOf(const LuaPlugin& i_plugin) {
  const Component* const tree = i_plugin.cardTree(MIRROR_SLOT_FIRST);
  REQUIRE(tree != nullptr);
  return std::get<GridLayout>(tree->node);
}

template <class Node>
const Node& nodeAt(const LuaPlugin& i_plugin, const size_t i_card) {
  return std::get<Node>(columnOf(i_plugin).cells.at(i_card)->node);
}

// The arguments of a plain press.
constexpr CallArgs PLAIN{CALL_KIND_PLAIN, 0, DIRECTION_UP, false};

}  // namespace

TEST_CASE("LuaPlugin: an empty script is a plugin with no card") {
  const auto loaded = loadScript("");
  CHECK_FALSE(loaded->plugin->error().has_value());
  CHECK_FALSE(loaded->plugin->hasCard());
  CHECK(loaded->plugin->cardTree(MIRROR_SLOT_FIRST) == nullptr);
}

TEST_CASE("LuaPlugin: an empty card has one empty cell") {
  const auto loaded = load("");
  CHECK_FALSE(loaded->plugin->error().has_value());
  CHECK(loaded->plugin->hasCard());
  CHECK(columnOf(*loaded->plugin).cells.size() == 1U);
  CHECK(columnOf(*loaded->plugin).cells.front() == nullptr);
  // No card for a mirror that does not run.
  CHECK(loaded->plugin->cardTree(MIRROR_SLOT_SECOND) == nullptr);
}

TEST_CASE("LuaPlugin: a second card, or a card after the load, is an error") {
  const auto twice = loadScript(R"(
    plugin.registerMirrorPluginCard{ build = function() end }
    plugin.registerMirrorPluginCard{ build = function() end }
  )");
  CHECK(has(twice->error(), "panel.lua:3:"));
  CHECK(has(twice->error(), "at most one card"));
  const auto late = loadScript(R"(
    task.spawn(function()
      plugin.registerMirrorPluginCard{ build = function() end }
    end)
  )");
  late->tick();
  CHECK(has(late->error(), "works while the plugin loads only"));
  const auto wrong = loadScript("plugin.registerMirrorPluginCard{ build = 5 }");
  CHECK(has(wrong->error(), "build must be a function"));
}

TEST_CASE("LuaPlugin: plugin and system say who and where") {
  const auto loaded = loadScript(R"(
    assert(plugin.name == "test" or plugin.name == "tasks", plugin.name)
    local platforms = { macos = true, windows = true, linux = true, web = true }
    assert(platforms[system.platform], system.platform)
  )");
  CHECK(loaded->error().empty());
}

TEST_CASE("LuaPlugin: IconButton has an icon, a text and a short form") {
  const auto loaded = load(R"(
    card:add(ui.IconButton{ icon = "volume-2", text = "Vol+", key = "VOLUME_UP" })
    card:add(ui.IconButton{ icon = "search", text = "Go", shell = "echo hi" })
    card:add(ui.IconButton{ icon = "mic", shell = "a", onReleased = function() end })
    card:add(ui.IconButton{ icon = "mic", onPressed = function() end, onReleased = function() end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  const auto& first = nodeAt<IconButton>(*loaded->plugin, 0U);
  CHECK(first.icon == std::string("\xee\x86\xab"));
  CHECK(first.text == "Vol+");
  REQUIRE(std::holds_alternative<KeyForm>(first.press));
  CHECK(std::get<KeyForm>(first.press).code == 24U);
  const auto& second = nodeAt<IconButton>(*loaded->plugin, 1U);
  REQUIRE(std::holds_alternative<ShellForm>(second.press));
  CHECK(std::get<ShellForm>(second.press).command == "echo hi");
  const auto& third = nodeAt<IconButton>(*loaded->plugin, 2U);
  CHECK(std::holds_alternative<ShellForm>(third.press));
  CHECK(std::holds_alternative<FunctionRef>(third.release));
  const auto& fourth = nodeAt<IconButton>(*loaded->plugin, 3U);
  CHECK(std::holds_alternative<FunctionRef>(fourth.press));
  CHECK(std::holds_alternative<FunctionRef>(fourth.release));
}

TEST_CASE("LuaPlugin: a key can be a number") {
  const auto loaded =
      load("card:add(ui.IconButton{ icon = \"mic\", key = 231 })");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  CHECK(std::get<KeyForm>(nodeAt<IconButton>(*loaded->plugin, 0U).press).code ==
        231U);
}

TEST_CASE("LuaPlugin: RotaryControl takes each form of action") {
  const auto loaded = load(R"(
    card:add(ui.RotaryControl{
      nudges = 4, size = 120,
      center = { key = "DPAD_CENTER" },
      rotate = { cw = { shell = "cw" }, ccw = function(steps) end },
      nudge = { up = { key = "DPAD_UP" }, left = function(d, p) end },
    })
    card:add(ui.RotaryControl{ rotate = function(steps) end,
                                nudge = { shell = "n" } })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  const auto& knob = nodeAt<RotaryControl>(*loaded->plugin, 0U);
  CHECK(knob.nudges == 4U);
  CHECK(knob.size == 120.0F);
  CHECK(std::get<KeyForm>(knob.actions.center).code == 23U);
  CHECK(std::get<ShellForm>(knob.actions.clockwise).command == "cw");
  CHECK(std::holds_alternative<FunctionRef>(knob.actions.counterClockwise));
  CHECK(std::get<KeyForm>(knob.actions.nudge.at(DIRECTION_UP)).code == 19U);
  CHECK(std::holds_alternative<FunctionRef>(
      knob.actions.nudge.at(DIRECTION_LEFT)));
  CHECK(std::holds_alternative<std::monostate>(
      knob.actions.nudge.at(DIRECTION_DOWN)));
  const auto& second = nodeAt<RotaryControl>(*loaded->plugin, 1U);
  CHECK(second.nudges == 8U);
  CHECK(second.size == 160.0F);
  CHECK(std::holds_alternative<FunctionRef>(second.actions.clockwise));
  CHECK(std::holds_alternative<FunctionRef>(second.actions.counterClockwise));
  CHECK(std::get<ShellForm>(second.actions.nudgeAll).command == "n");
}

TEST_CASE("LuaPlugin: GridLayout holds cells, and a grid can hold a grid") {
  const auto loaded = load(R"(
    local inner = ui.GridLayout{ rows = 1, cols = 2 }
    inner:at(1, 2, ui.IconButton{ icon = "mic", text = "A" })
    local outer = ui.GridLayout{ rows = 2, cols = 1, title = "T" }
    outer:at(2, 1, inner)
    card:add(outer)
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  const auto& outer = nodeAt<GridLayout>(*loaded->plugin, 0U);
  CHECK(outer.title == "T");
  CHECK(outer.cells.at(0) == nullptr);
  const auto& inner = std::get<GridLayout>(outer.cells.at(1)->node);
  CHECK(inner.cells.at(0) == nullptr);
  CHECK(std::holds_alternative<IconButton>(inner.cells.at(1)->node));
}

TEST_CASE("LuaPlugin: Custom has a size and functions") {
  const auto loaded = load(R"(
    card:add(ui.Custom{ width = 100, height = 50, draw = function(ui) end,
                         release_all = function() end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  const auto& custom = nodeAt<Custom>(*loaded->plugin, 0U);
  CHECK(custom.width == 100.0F);
  CHECK(custom.height == 50.0F);
  CHECK(custom.releaseAll.has_value());
}

TEST_CASE(
    "LuaPlugin: a wrong argument is an error with the file and the line") {
  const auto loaded = loadScript("local a = 1\n\nui.IconButton{ icon = 5 }\n");
  REQUIRE(loaded->plugin->error().has_value());
  CHECK(has(errorOf(*loaded->plugin), "panel.lua:3:"));
  CHECK(has(errorOf(*loaded->plugin), "icon"));
  CHECK(has(errorOf(*loaded->plugin), "stack traceback"));
  // Off: no card.
  CHECK(loaded->plugin->cardTree(MIRROR_SLOT_FIRST) == nullptr);
}

TEST_CASE("LuaPlugin: an unknown icon or key is an error") {
  const auto icon =
      loadScript("ui.IconButton{ icon = \"volume-3\", text = \"x\" }");
  REQUIRE(icon->plugin->error().has_value());
  CHECK(has(errorOf(*icon->plugin), "panel.lua:1:"));
  CHECK(has(errorOf(*icon->plugin), "unknown icon \"volume-3\""));
  const auto key =
      loadScript("ui.IconButton{ icon = \"mic\", key = \"VOLUME_SIDEWAYS\" }");
  REQUIRE(key->plugin->error().has_value());
  CHECK(has(errorOf(*key->plugin), "unknown key \"VOLUME_SIDEWAYS\""));
}

TEST_CASE("LuaPlugin: a field that is not known is an error") {
  const auto loaded =
      loadScript("ui.IconButton{ icon = \"mic\", txt = \"x\" }");
  REQUIRE(loaded->plugin->error().has_value());
  CHECK(has(errorOf(*loaded->plugin), "unknown field \"txt\""));
}

TEST_CASE("LuaPlugin: each bad argument of a component is refused") {
  for (const char* const script : {
           "ui.RotaryControl{ nudges = 6 }",
           "ui.RotaryControl{ size = 10 }",
           "ui.RotaryControl{ nudge = { sideways = { key = \"A\" } } }",
           "ui.RotaryControl{ rotate = 5 }",
           "ui.GridLayout{ rows = 0, cols = 1 }",
           "ui.GridLayout{ rows = 1 }",
           "ui.Custom{ width = 10, height = 10 }",
           "ui.Custom{ width = 0, height = 10, draw = function() end }",
           "local g = ui.GridLayout{ rows = 1, cols = 1 } g:at(2, 1, "
           "ui.GridLayout{ rows = 1, cols = 1 })",
           "local g = ui.GridLayout{ rows = 1, cols = 1 } g:at(0, 1, "
           "ui.GridLayout{ rows = 1, cols = 1 })",
           "local g = ui.GridLayout{ rows = 1, cols = 1 } g:at(1, 0, "
           "ui.GridLayout{ rows = 1, cols = 1 })",
           "local g = ui.GridLayout{ rows = 1, cols = 1 } g:at(1, 1, 5)",
           "local g = ui.GridLayout{ rows = 1, cols = 1 } g:at(1, 1, g)",
           "local b = ui.IconButton{ icon = \"mic\" } local g = ui.GridLayout{ "
           "rows = 1, cols = 2 } g:at(1, 1, b) g:at(1, 2, b)",
           "card:add(5)",
           "ui.IconButton{ icon = \"mic\", key = \"A\", shell = \"x\" }",
           "ui.line(0, 0, 1, 1)",
       }) {
    INFO(script);
    const auto loaded = load(script);
    CHECK(loaded->plugin->error().has_value());
  }
}

TEST_CASE("LuaPlugin: a card with buttons that are too narrow is refused") {
  const auto loaded = load(R"(
    local g = ui.GridLayout{ rows = 1, cols = 6, title = "WIDE" }
    for i = 1, 6 do g:at(1, i, ui.IconButton{ icon = "mic", text = "x" }) end
    card:add(g)
  )");
  REQUIRE(loaded->plugin->error().has_value());
  CHECK(has(errorOf(*loaded->plugin), "panel.lua:5:"));
  CHECK(has(errorOf(*loaded->plugin), "icon button"));
}

TEST_CASE("LuaPlugin: the same component cannot be placed twice") {
  const auto loaded = load(R"(
    local b = ui.IconButton{ icon = "mic" }
    card:add(b)
    card:add(b)
  )");
  REQUIRE(loaded->plugin->error().has_value());
  CHECK(has(errorOf(*loaded->plugin), "panel.lua:5:"));
}

TEST_CASE("LuaPlugin: an unsafe library or function is not there") {
  const auto loaded = loadScript(R"(
    local names = { "io", "os", "package", "debug", "dofile", "loadfile", "load",
                    "loadstring", "coroutine", "collectgarbage_not" }
    local seen = {}
    for _, name in ipairs(names) do
      if _G[name] ~= nil then seen[#seen + 1] = name end
    end
    assert(#seen == 1 and seen[1] == "coroutine" or #seen == 0, table.concat(seen, ","))
    assert(string.format("%d", 3) == "3")
    assert(math.floor(2.5) == 2)
    assert(utf8.char(72) == "H")
    assert(table.concat({ 1, 2 }, "-") == "1-2")
    assert(type(print) == "function")
  )");
  CHECK_FALSE(loaded->plugin->error().has_value());
  CHECK(errorOf(*loaded->plugin).empty());
}

TEST_CASE("LuaPlugin: print goes to the plugin log") {
  const auto loaded = loadScript("print('hello', 1, nil)\nprint('a\\nb')");
  CHECK_FALSE(loaded->plugin->error().has_value());
  const auto& lines = loaded->plugin->log().lines();
  REQUIRE(lines.size() == 4U);
  CHECK(lines[0].text == "hello\t1\tnil");
  CHECK(lines[0].level == PLUGIN_LOG_LEVEL_INFO);
  CHECK(lines[1].text == "a");
  CHECK(lines[2].text == "b");
  CHECK(lines[3].text == "loaded: 0 options");
}

TEST_CASE("LuaPlugin: an error goes to the plugin log") {
  const auto loaded = loadScript("print('before')\nerror('broke')");
  REQUIRE(loaded->plugin->error().has_value());
  const auto& lines = loaded->plugin->log().lines();
  REQUIRE(lines.size() >= 2U);
  CHECK(lines[0].text == "before");
  CHECK(lines[1].level == PLUGIN_LOG_LEVEL_ERROR);
  CHECK(has(lines[1].text, "panel.lua:2: broke"));
}

TEST_CASE("LuaPlugin: a plugin that is off has no state and no error") {
  const Manifest manifest = manifestOf();
  const auto off = LuaPlugin::off(manifest, "/plugins/test");
  CHECK(off->isOff());
  CHECK_FALSE(off->error().has_value());
  CHECK(off->folder() == "/plugins/test");
  CHECK(off->registry().options.empty());
  CHECK_FALSE(off->hasCard());
  off->startCard(MIRROR_SLOT_FIRST);
  CHECK(off->cardTree(MIRROR_SLOT_FIRST) == nullptr);
  CHECK(off->taskCount() == 0U);
}

TEST_CASE("LuaPlugin: require finds a file of files, by its dots") {
  const TempFolder folder;
  folder.write("panel.lua", R"(
    local keys = require("keys")
    local again = require("keys")
    assert(keys == again and keys.volume == "VOLUME_UP")
    assert(require("gen.names").home == "HOME")
    plugin.registerMirrorPluginCard{ build = function(card)
      card:add(ui.IconButton{ icon = "mic", key = keys.volume })
    end }
  )");
  folder.write("keys.lua", "return { volume = 'VOLUME_UP' }");
  folder.write("gen/names.lua", "return { home = 'HOME' }");
  const auto plugin = LuaPlugin::load(manifestOf({"keys.lua", "gen/names.lua"}),
                                      folder.path(), {});
  CHECK(errorOf(*plugin).empty());
  plugin->startCard(MIRROR_SLOT_FIRST);
  CHECK(std::get<KeyForm>(nodeAt<IconButton>(*plugin, 0U).press).code == 24U);
}

TEST_CASE("LuaPlugin: require refuses a bad name, or a file not in files") {
  for (const char* const name : {"../outside", "sub/file", "sub\\\\file", "..",
                                 ".sub", "sub.", "missing", "other", ""}) {
    const TempFolder folder;
    folder.write("panel.lua", std::string("require('") + name + "')");
    folder.write("sub/file.lua", "return 1");
    folder.write("other.lua", "return 1");
    const auto plugin =
        LuaPlugin::load(manifestOf({"sub/file.lua"}), folder.path(), {});
    INFO(name);
    REQUIRE(plugin->error().has_value());
    CHECK(has(errorOf(*plugin), "panel.lua:1:"));
  }
}

TEST_CASE("LuaPlugin: require says which file is missing") {
  const TempFolder folder;
  folder.write("panel.lua", "require('gen.x')");
  const auto absent = LuaPlugin::load(manifestOf(), folder.path(), {});
  CHECK(has(errorOf(*absent),
            "module 'gen.x' not found: gen/x.lua is not in the files of "
            "plugin.toml"));
  const auto gone =
      LuaPlugin::load(manifestOf({"gen/x.lua"}), folder.path(), {});
  CHECK(has(errorOf(*gone), "is in files, but not in the plugin"));
}

TEST_CASE("LuaPlugin: require of a file that does not compile gives its line") {
  const TempFolder folder;
  folder.write("panel.lua", "require('bad')");
  folder.write("bad.lua", "local x = 1\nlocal = 2\n");
  const auto plugin =
      LuaPlugin::load(manifestOf({"bad.lua"}), folder.path(), {});
  REQUIRE(plugin->error().has_value());
  CHECK(has(errorOf(*plugin), "bad.lua:2:"));
}

TEST_CASE("LuaPlugin: a compiled chunk does not load") {
  const TempFolder folder;
  folder.write("panel.lua", "require('blob')");
  folder.write("blob.lua", std::string("\x1bLua\x54\x00", 6U));
  const auto plugin =
      LuaPlugin::load(manifestOf({"blob.lua"}), folder.path(), {});
  REQUIRE(plugin->error().has_value());
}

TEST_CASE("LuaPlugin: modules that require each other are refused") {
  const TempFolder folder;
  folder.write("panel.lua", "require('a')");
  folder.write("a.lua", "require('b')");
  folder.write("b.lua", "require('a')");
  const auto plugin =
      LuaPlugin::load(manifestOf({"a.lua", "b.lua"}), folder.path(), {});
  REQUIRE(plugin->error().has_value());
  CHECK(has(errorOf(*plugin), "require each other"));
}

TEST_CASE("LuaPlugin: too much memory stops the plugin") {
  Limits limits;
  limits.memoryBytes = uint64_t{1} << 20U;
  const auto table =
      loadScript("local t = {} for i = 1, 1e7 do t[i] = i end", limits);
  REQUIRE(table->plugin->error().has_value());
  CHECK(has(errorOf(*table->plugin), "memory"));
  const auto text = loadScript("local s = string.rep('x', 100000000)", limits);
  REQUIRE(text->plugin->error().has_value());
  CHECK(has(errorOf(*text->plugin), "memory"));
}

TEST_CASE("LuaPlugin: a loop that does not end stops the plugin") {
  const auto loaded = loadScript("local n = 0\nwhile true do n = n + 1 end\n");
  REQUIRE(loaded->plugin->error().has_value());
  CHECK(has(errorOf(*loaded->plugin), "instructions"));
  CHECK(has(errorOf(*loaded->plugin), "panel.lua:2:"));
}

TEST_CASE("LuaPlugin: a short plugin uses little memory") {
  const auto loaded = load(
      "card:add(ui.IconButton{ icon = \"mic\", text = \"x\", key = \"A\" })");
  CHECK(loaded->plugin->memoryUsed() < (uint64_t{1} << 20U));
  CHECK(loaded->plugin->memoryUsed() > 0U);
}

TEST_CASE("LuaPlugin: a missing entry file is an error") {
  const TempFolder folder;
  const auto plugin = LuaPlugin::load(manifestOf(), folder.path(), {});
  REQUIRE(plugin->error().has_value());
  CHECK(has(errorOf(*plugin), "panel.lua"));
  CHECK(testsupport::Required::of(plugin->error()).code ==
        base::ERROR_CODE_NOT_FOUND);
}

TEST_CASE("LuaPlugin: a function action uses the channels") {
  const auto loaded = load(R"(
    card:add(ui.IconButton{ icon = "mic", onPressed = function()
      scrcpyChannel.key("VOLUME_UP", "down")
      scrcpyChannel.key(25, "up")
      scrcpyChannel.key("BACK")
      scrcpyChannel.touch("down", 500, 250, 3)
      scrcpyChannel.touch("up", 1000, 0)
      scrcpyChannel.text("héllo")
      adbDeviceChannel.shell("echo done")
    end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  const auto& button = nodeAt<IconButton>(*loaded->plugin, 0U);
  loaded->plugin->call(std::get<FunctionRef>(button.press), PLAIN,
                       MIRROR_SLOT_FIRST);
  CHECK_FALSE(loaded->plugin->error().has_value());
  const std::vector<std::string> expected = {
      "key down 24",          "key up 25",
      "key down 4",           "key up 4",
      "touch down 500 250 3", "touch up 1000 0 0",
      "text héllo",           "shell echo done"};
  CHECK(loaded->device.calls == expected);
}

TEST_CASE("LuaPlugin: the arguments of rotate and nudge") {
  const auto loaded = load(R"(
    card:add(ui.RotaryControl{
      rotate = function(steps) adbDeviceChannel.shell("r " .. steps) end,
      nudge = function(direction, pressed)
        adbDeviceChannel.shell(direction .. " " .. tostring(pressed))
      end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  const auto& knob = nodeAt<RotaryControl>(*loaded->plugin, 0U);
  loaded->plugin->call(std::get<FunctionRef>(knob.actions.clockwise),
                       {CALL_KIND_ROTATE, -1, DIRECTION_UP, false},
                       MIRROR_SLOT_FIRST);
  loaded->plugin->call(std::get<FunctionRef>(knob.actions.nudgeAll),
                       {CALL_KIND_NUDGE, 0, DIRECTION_DOWN_LEFT, true},
                       MIRROR_SLOT_FIRST);
  const std::vector<std::string> expected = {"shell r -1",
                                             "shell down-left true"};
  CHECK(loaded->device.calls == expected);
}

TEST_CASE(
    "LuaPlugin: scrcpyChannel.text is sent in pieces of at most 300 bytes") {
  const auto loaded = load(R"(
    card:add(ui.IconButton{ icon = "mic", onPressed = function()
      scrcpyChannel.text(string.rep("a", 299) .. "é" .. string.rep("b", 400))
    end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  loaded->plugin->call(
      std::get<FunctionRef>(nodeAt<IconButton>(*loaded->plugin, 0U).press),
      PLAIN, MIRROR_SLOT_FIRST);
  REQUIRE(loaded->device.calls.size() == 3U);
  // The first piece stops before the two bytes of é: they would not fit.
  CHECK(loaded->device.calls.at(0).size() ==
        std::string("text ").size() + 299U);
  CHECK(loaded->device.calls.at(1).size() ==
        std::string("text ").size() + 2U + 298U);
}

TEST_CASE(
    "LuaPlugin: a wrong argument of a channel is an error with its line") {
  for (const char* const call :
       {"scrcpyChannel.key('NOPE')", "scrcpyChannel.key('A', 'sideways')",
        "scrcpyChannel.touch('down', 'x', 0)",
        "scrcpyChannel.touch('down', 0, 0, 10)",
        "scrcpyChannel.touch('hold', 0, 0)", "scrcpyChannel.text(5)",
        "adbDeviceChannel.shell('')", "adbDeviceChannel.shell()"}) {
    INFO(call);
    const auto loaded = load(std::string("card:add(ui.IconButton{ icon = "
                                         "'mic', onPressed = function()\n") +
                             call + "\nend })");
    REQUIRE_FALSE(loaded->plugin->error().has_value());
    loaded->plugin->call(
        std::get<FunctionRef>(nodeAt<IconButton>(*loaded->plugin, 0U).press),
        PLAIN, MIRROR_SLOT_FIRST);
    REQUIRE(loaded->plugin->error().has_value());
    CHECK(has(errorOf(*loaded->plugin), "panel.lua:3:"));
  }
}

TEST_CASE("LuaPlugin: an error in a function turns the plugin off") {
  const auto loaded = load(R"(
    card:add(ui.IconButton{ icon = "mic", onPressed = function()
      adbDeviceChannel.shell("one")
      error("broken")
    end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  const FunctionRef press =
      std::get<FunctionRef>(nodeAt<IconButton>(*loaded->plugin, 0U).press);
  loaded->plugin->call(press, PLAIN, MIRROR_SLOT_FIRST);
  REQUIRE(loaded->plugin->error().has_value());
  CHECK(has(errorOf(*loaded->plugin), "panel.lua:5: broken"));
  CHECK(loaded->device.calls.size() == 1U);
  // Off: nothing runs again.
  loaded->plugin->call(press, PLAIN, MIRROR_SLOT_FIRST);
  CHECK(loaded->device.calls.size() == 1U);
  // The tree is still there, as data.
  CHECK(std::holds_alternative<IconButton>(
      columnOf(*loaded->plugin).cells.front()->node));
}

TEST_CASE("LuaPlugin: a handler that runs too long turns the plugin off") {
  // A handler is a task: the frame's budget yields it, and it ends after the
  // task's time with no wait. The fake clock goes 1 ms at each look.
  Limits limits;
  limits.taskTime = std::chrono::milliseconds(50);
  const auto loaded = load(R"(
    card:add(ui.IconButton{ icon = "mic", onPressed = function()
      while true do end
    end })
  )",
                           limits);
  *loaded->clock.step = std::chrono::milliseconds(1);
  loaded->plugin->call(
      std::get<FunctionRef>(nodeAt<IconButton>(*loaded->plugin, 0U).press),
      PLAIN, MIRROR_SLOT_FIRST);
  CHECK_FALSE(loaded->plugin->error().has_value());
  CHECK(loaded->plugin->taskCount() == 1U);
  uint32_t frames = 0U;
  while (!loaded->plugin->error() && frames < 1000U) {
    loaded->tick();
    ++frames;
  }
  REQUIRE(loaded->plugin->error().has_value());
  CHECK(has(errorOf(*loaded->plugin), "with no wait"));
  // It ran in many frames, not in one.
  CHECK(frames > 5U);
}

TEST_CASE("LuaPlugin: the limit is for each call, not for all") {
  Limits limits;
  limits.instructions = 20000U;
  const auto loaded = load(R"(
    card:add(ui.IconButton{ icon = "mic", onPressed = function()
      local n = 0
      for i = 1, 3000 do n = n + i end
    end })
  )",
                           limits);
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  const FunctionRef press =
      std::get<FunctionRef>(nodeAt<IconButton>(*loaded->plugin, 0U).press);
  for (uint32_t index = 0U; index < 20U; ++index) {
    loaded->plugin->call(press, PLAIN, MIRROR_SLOT_FIRST);
  }
  CHECK_FALSE(loaded->plugin->error().has_value());
}

TEST_CASE("LuaPlugin: dev and panel are gone") {
  const auto loaded = loadScript("assert(dev == nil)\nassert(panel == nil)");
  CHECK_FALSE(loaded->plugin->error().has_value());
}

namespace {

class RecordingCanvas final : public CustomCanvas {
 public:
  std::vector<std::string> calls;
  HitResult next;
  MouseInArea where{3.0F, 4.0F, 1.0F};

  void line(float i_x1, float i_y1, float i_x2, float i_y2,
            const DrawStyle& i_style) override {
    calls.push_back(std::format("line {} {} {} {} {}", i_x1, i_y1, i_x2, i_y2,
                                i_style.stroke ? int(*i_style.stroke) : -1));
  }
  void rect(float i_x, float i_y, float i_width, float i_height,
            const DrawStyle& i_style) override {
    calls.push_back(std::format("rect {} {} {} {} r{} fill{}", i_x, i_y,
                                i_width, i_height, i_style.radius,
                                i_style.fill ? int(*i_style.fill) : -1));
  }
  void circle(float i_x, float i_y, float i_radius,
              const DrawStyle& /*i_style*/) override {
    calls.push_back(std::format("circle {} {} {}", i_x, i_y, i_radius));
  }
  void arc(float i_x, float i_y, float i_radius, float i_from, float i_to,
           const DrawStyle& /*i_style*/) override {
    calls.push_back(
        std::format("arc {} {} {} {} {}", i_x, i_y, i_radius, i_from, i_to));
  }
  void text(float i_x, float i_y, std::string_view i_utf8,
            const DrawStyle& i_style) override {
    calls.push_back(std::format("text {} {} {} size{}", i_x, i_y, i_utf8,
                                int(i_style.size)));
  }
  void icon(float i_x, float i_y, std::string_view i_glyph,
            const DrawStyle& /*i_style*/) override {
    calls.push_back(std::format("icon {} {} {}", i_x, i_y, i_glyph.size()));
  }
  HitResult hit(std::string_view i_id, float, float, float, float) override {
    calls.push_back(std::format("hit {}", i_id));
    return next;
  }
  MouseInArea mouse() override { return where; }
};

}  // namespace

TEST_CASE("LuaPlugin: a draw function keeps the instruction limit") {
  const auto loaded = load(R"(
    card:add(ui.Custom{ width = 10, height = 10, draw = function(c)
      while true do end
    end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  RecordingCanvas canvas;
  loaded->plugin->drawCustom(nodeAt<Custom>(*loaded->plugin, 0U), canvas,
                             MIRROR_SLOT_FIRST);
  REQUIRE(loaded->plugin->error().has_value());
  CHECK(has(errorOf(*loaded->plugin), "instructions"));
}

TEST_CASE("LuaPlugin: a Custom area draws with the drawing calls") {
  const auto loaded = load(R"(
    card:add(ui.Custom{ width = 100, height = 50, draw = function(ui)
      ui.line(0, 1, 2, 3, { stroke = "accent", width = 2 })
      ui.rect(1, 2, 3, 4, { fill = "raised", radius = 5 })
      ui.circle(5, 5, 4)
      ui.arc(5, 5, 4, 0, 3.14, { stroke = "focus" })
      ui.text(1, 1, "FAN", { size = "small", fill = "dim" })
      ui.icon(2, 2, "mic")
      local h = ui.hit("knob", 0, 0, 10, 10)
      local mx, my, wheel = ui.mouse()
      if h.pressed and h.hovered then adbDeviceChannel.shell("pressed " .. mx .. " " .. my .. " " .. wheel) end
    end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  const auto& custom = nodeAt<Custom>(*loaded->plugin, 0U);
  RecordingCanvas canvas;
  canvas.next.pressed = true;
  canvas.next.hovered = true;
  loaded->plugin->drawCustom(custom, canvas, MIRROR_SLOT_FIRST);
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  REQUIRE(canvas.calls.size() == 7U);
  CHECK(canvas.calls.at(0) == "line 0 1 2 3 12");
  CHECK(canvas.calls.at(1) == "rect 1 2 3 4 r5 fill3");
  CHECK(canvas.calls.at(4) == "text 1 1 FAN size1");
  CHECK(canvas.calls.at(6) == "hit knob");
  const std::vector<std::string> expected = {"shell pressed 3.0 4.0 1.0"};
  CHECK(loaded->device.calls == expected);
}

TEST_CASE("LuaPlugin: a wrong drawing call turns the plugin off") {
  const auto loaded = load(R"(
    card:add(ui.Custom{ width = 10, height = 10, draw = function(ui)
      ui.rect(0, 0, 5, 5, { fill = "mauve" })
    end })
  )");
  RecordingCanvas canvas;
  loaded->plugin->drawCustom(nodeAt<Custom>(*loaded->plugin, 0U), canvas,
                             MIRROR_SLOT_FIRST);
  REQUIRE(loaded->plugin->error().has_value());
  CHECK(has(errorOf(*loaded->plugin), "panel.lua:4:"));
  CHECK(has(errorOf(*loaded->plugin), "unknown color \"mauve\""));
}

TEST_CASE("LuaPlugin: release_all of a Custom area runs") {
  const auto loaded = load(R"(
    card:add(ui.Custom{ width = 10, height = 10, draw = function(ui) end,
      release_all = function() scrcpyChannel.touch("up", 5, 6, 2) end })
    card:add(ui.Custom{ width = 10, height = 10, draw = function(ui) end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  loaded->plugin->releaseCustom(nodeAt<Custom>(*loaded->plugin, 0U),
                                MIRROR_SLOT_FIRST);
  loaded->plugin->releaseCustom(nodeAt<Custom>(*loaded->plugin, 1U),
                                MIRROR_SLOT_FIRST);
  const std::vector<std::string> expected = {"touch up 5 6 2"};
  CHECK(loaded->device.calls == expected);
}

TEST_CASE("LuaPlugin: IconButton takes onPressed and onReleased, not press") {
  const auto loaded = load(R"(
    card:add(ui.IconButton{ icon = "mic", press = function() end })
  )");
  REQUIRE(loaded->plugin->error().has_value());
  CHECK(has(errorOf(*loaded->plugin), "unknown field \"press\""));
  const auto both = load(R"(
    card:add(ui.IconButton{ icon = "mic", key = "A", onPressed = function() end })
  )");
  REQUIRE(both->plugin->error().has_value());
  CHECK(has(errorOf(*both->plugin), "use one of key, shell and onPressed"));
  const auto notFunction = load(R"(
    card:add(ui.IconButton{ icon = "mic", onReleased = "ls" })
  )");
  REQUIRE(notFunction->plugin->error().has_value());
  CHECK(has(errorOf(*notFunction->plugin), "onReleased must be a function"));
}

TEST_CASE("LuaPlugin: onPressed and onReleased are called with nothing") {
  const auto loaded = load(R"(
    card:add(ui.IconButton{ icon = "mic",
      onPressed = function(...)
        if select("#", ...) ~= 0 then error("args") end
      end,
      onReleased = function() adbDeviceChannel.shell("up") end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  const auto& button = nodeAt<IconButton>(*loaded->plugin, 0U);
  loaded->plugin->call(std::get<FunctionRef>(button.press), PLAIN,
                       MIRROR_SLOT_FIRST);
  loaded->plugin->call(std::get<FunctionRef>(button.release), PLAIN,
                       MIRROR_SLOT_FIRST);
  CHECK_FALSE(loaded->plugin->error().has_value());
  CHECK(loaded->device.calls == std::vector<std::string>{"shell up"});
}

TEST_CASE("LuaPlugin: the knob's center and nudge take onPressed/onReleased") {
  const auto loaded = load(R"(
    card:add(ui.RotaryControl{
      center = { onPressed = function() adbDeviceChannel.shell("c down") end,
                 onReleased = function() adbDeviceChannel.shell("c up") end },
      nudge = { onPressed = function(direction) adbDeviceChannel.shell(direction .. " down") end,
                onReleased = function(direction) adbDeviceChannel.shell(direction .. " up") end } })
    card:add(ui.RotaryControl{
      nudge = { up = { onReleased = function(d) end }, left = { shell = "l" } } })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  const auto& knob = nodeAt<RotaryControl>(*loaded->plugin, 0U);
  const auto& center = std::get<PressedForm>(knob.actions.center);
  REQUIRE(center.pressed.has_value());
  REQUIRE(center.released.has_value());
  const auto& nudge = std::get<PressedForm>(knob.actions.nudgeAll);
  loaded->plugin->call(testsupport::Required::of(center.pressed), PLAIN,
                       MIRROR_SLOT_FIRST);
  loaded->plugin->call(testsupport::Required::of(center.released), PLAIN,
                       MIRROR_SLOT_FIRST);
  loaded->plugin->call(testsupport::Required::of(nudge.pressed),
                       {CALL_KIND_DIRECTION, 0, DIRECTION_UP_LEFT, false},
                       MIRROR_SLOT_FIRST);
  loaded->plugin->call(testsupport::Required::of(nudge.released),
                       {CALL_KIND_DIRECTION, 0, DIRECTION_UP_LEFT, false},
                       MIRROR_SLOT_FIRST);
  const std::vector<std::string> expected = {
      "shell c down", "shell c up", "shell up-left down", "shell up-left up"};
  CHECK(loaded->device.calls == expected);
  // One for each direction.
  const auto& second = nodeAt<RotaryControl>(*loaded->plugin, 1U);
  const auto& up = std::get<PressedForm>(second.actions.nudge.at(DIRECTION_UP));
  CHECK_FALSE(up.pressed.has_value());
  CHECK(up.released.has_value());
  CHECK(std::holds_alternative<ShellForm>(
      second.actions.nudge.at(DIRECTION_LEFT)));
}

TEST_CASE("LuaPlugin: rotate does not take onPressed") {
  const auto loaded = load(R"(
    card:add(ui.RotaryControl{ rotate = { onPressed = function() end } })
  )");
  REQUIRE(loaded->plugin->error().has_value());
  CHECK(has(errorOf(*loaded->plugin), "unknown field \"onPressed\""));
}

TEST_CASE("LuaPlugin: at most 16 commands wait for an answer") {
  const auto loaded = load(R"(
    card:add(ui.IconButton{ icon = "mic", onPressed = function()
      local out, why = adbDeviceChannel.exec("a")
      if why == "busy" then adbDeviceChannel.shell("refused " .. why) end
    end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  const FunctionRef press =
      std::get<FunctionRef>(nodeAt<IconButton>(*loaded->plugin, 0U).press);
  for (uint32_t index = 0U; index < 17U; ++index) {
    loaded->plugin->call(press, PLAIN, MIRROR_SLOT_FIRST);
  }
  CHECK(loaded->device.lastTicket == 16U);
  CHECK(loaded->device.calls.back() == "shell refused busy");
  // An answer makes room for one more.
  loaded->device.calls.clear();
  loaded->device.answers.push_back({3U, EXEC_STATUS_OK, {}});
  loaded->tick();
  loaded->plugin->call(press, PLAIN, MIRROR_SLOT_FIRST);
  CHECK(loaded->device.calls == std::vector<std::string>{"exec a"});
}

TEST_CASE("LuaPlugin: Slider takes min, max and step, and starts at min") {
  const auto loaded = load(R"(
    card:add(ui.Slider{ min = 0, max = 100, step = 5 })
    card:add(ui.Slider{ min = 0.5, max = 2.5, step = 0.25, value = 1.1 })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  const auto& whole = nodeAt<Slider>(*loaded->plugin, 0U);
  CHECK(whole.whole);
  CHECK(whole.min == 0.0);
  CHECK(whole.max == 100.0);
  CHECK(whole.step == 5.0);
  CHECK(whole.value == 0.0);
  const auto& fraction = nodeAt<Slider>(*loaded->plugin, 1U);
  CHECK_FALSE(fraction.whole);
  CHECK(fraction.value == 1.0);  // 1.1 fits the step of 0.25 as 1.0
}

TEST_CASE("LuaPlugin: a wrong Slider is an error that says why") {
  const std::pair<const char*, const char*> cases[] = {
      {"ui.Slider{ max = 10, step = 1 }", "needs min, max and step"},
      {"ui.Slider{ min = 0, max = 10 }", "needs min, max and step"},
      {"ui.Slider{ min = 5, max = 5, step = 1 }", "min must be less than max"},
      {"ui.Slider{ min = 9, max = 5, step = 1 }", "min must be less than max"},
      {"ui.Slider{ min = 0, max = 5, step = 0 }", "step must be more than 0"},
      {"ui.Slider{ min = 0, max = 5, step = -1 }", "step must be more than 0"},
      {"ui.Slider{ min = 0, max = 5, step = 6 }", "at most max - min"},
      {"ui.Slider{ min = '0', max = 5, step = 1 }", "must be a number"},
      {"ui.Slider{ min = 0, max = 5, step = 1, value = 'a' }",
       "must be a number"},
      {"ui.Slider{ min = 0, max = 5, step = 1, onChanged = 3 }",
       "must be a function"},
      {"ui.Slider{ min = 0, max = 5, step = 1, color = 1 }",
       "unknown field \"color\""},
      {"ui.Slider(5)", "needs a table"}};
  for (const auto& [call, why] : cases) {
    INFO(call);
    const auto loaded = load(std::string("card:add(") + call + ")");
    REQUIRE(loaded->plugin->error().has_value());
    CHECK(has(errorOf(*loaded->plugin), why));
    CHECK(has(errorOf(*loaded->plugin), "panel.lua:2:"));
  }
}

TEST_CASE("LuaPlugin: getValue gives an integer for whole numbers") {
  const auto loaded = load(R"(
    local whole = ui.Slider{ min = 0, max = 10, step = 1, value = 4 }
    local real = ui.Slider{ min = 0, max = 1, step = 0.1, value = 0.3 }
    assert(whole:getValue() == 4)
    assert(math.type(whole:getValue()) == "integer")
    assert(real:getValue() == 0.3)
    assert(math.type(real:getValue()) == "float")
    card:add(whole)
    card:add(real)
  )");
  CHECK_FALSE(loaded->plugin->error().has_value());
  CHECK(errorOf(*loaded->plugin).empty());
}

TEST_CASE("LuaPlugin: setValue keeps the value in range and on a step") {
  const auto loaded = load(R"(
    local s = ui.Slider{ min = 0, max = 100, step = 5 }
    assert(s:setValue(37) == 35)
    assert(s:getValue() == 35)
    assert(s:setValue(12.0) == 10)             -- a float, shown as a whole number
    assert(math.type(s:getValue()) == "integer")
    assert(s:setValue(-30) == 0)
    assert(s:setValue(1e6) == 100)
    local f = ui.Slider{ min = 0, max = 1, step = 0.1 }
    assert(f:setValue(0.33) == 0.3)
    assert(f:setValue(1) == 1.0)               -- an integer, kept as a float
    assert(math.type(f:getValue()) == "float")
    card:add(s)
  )");
  CHECK_FALSE(loaded->plugin->error().has_value());
  CHECK(errorOf(*loaded->plugin).empty());
  CHECK(nodeAt<Slider>(*loaded->plugin, 0U).value == 100.0);
}

TEST_CASE("LuaPlugin: setValue and getValue are wrong on other things") {
  const std::pair<const char*, const char*> cases[] = {
      {"ui.Slider{ min = 0, max = 1, step = 1 }:setValue('a')",
       "must be a number"},
      {"ui.Slider{ min = 0, max = 1, step = 1 }:setValue()",
       "must be a number"},
      {"ui.Slider{ min = 0, max = 1, step = 1 }:setValue(0/0)", "finite"},
      {"ui.Slider{ min = 0, max = 1, step = 1 }:setValue(1/0)", "finite"},
      {"ui.GridLayout{ rows = 1, cols = 1 }:getValue()",
       "GridLayout has no method getValue"},
      {"ui.GridLayout{ rows = 1, cols = 1 }:setValue(1)",
       "GridLayout has no method setValue"},
      {"ui.IconButton{ icon = 'mic' }:getValue()",
       "IconButton has no method getValue"}};
  for (const auto& [call, why] : cases) {
    INFO(call);
    const auto loaded = load(call);
    REQUIRE(loaded->plugin->error().has_value());
    CHECK(has(errorOf(*loaded->plugin), why));
  }
}

TEST_CASE("LuaPlugin: a function can set and read a slider") {
  const auto loaded = load(R"(
    local s = ui.Slider{ min = 0, max = 10, step = 1,
      onChanged = function(value) adbDeviceChannel.shell("changed " .. math.type(value) .. " " .. value) end }
    card:add(s)
    card:add(ui.IconButton{ icon = "mic", onPressed = function()
      s:setValue(s:getValue() + 3)
      adbDeviceChannel.shell("value " .. s:getValue())
    end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  const FunctionRef press =
      std::get<FunctionRef>(nodeAt<IconButton>(*loaded->plugin, 1U).press);
  loaded->plugin->call(press, PLAIN, MIRROR_SLOT_FIRST);
  loaded->plugin->call(press, PLAIN, MIRROR_SLOT_FIRST);
  // setValue is the script's own change: it does not call onChanged.
  CHECK(loaded->device.calls ==
        std::vector<std::string>{"shell value 3", "shell value 6"});
  CHECK(nodeAt<Slider>(*loaded->plugin, 0U).value == 6.0);
}

TEST_CASE("LuaPlugin: onChanged gets the value, whole or not") {
  const auto loaded = load(R"(
    card:add(ui.Slider{ min = 0, max = 10, step = 1,
      onChanged = function(value) adbDeviceChannel.shell(math.type(value) .. " " .. value) end })
    card:add(ui.Slider{ min = 0, max = 1, step = 0.5,
      onChanged = function(value) adbDeviceChannel.shell(math.type(value) .. " " .. value) end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  CallArgs args;
  args.kind = CALL_KIND_VALUE;
  args.value = 7.0;
  args.whole = true;
  loaded->plugin->call(
      testsupport::Required::of(nodeAt<Slider>(*loaded->plugin, 0U).onChanged),
      args, MIRROR_SLOT_FIRST);
  args.value = 0.5;
  args.whole = false;
  loaded->plugin->call(
      testsupport::Required::of(nodeAt<Slider>(*loaded->plugin, 1U).onChanged),
      args, MIRROR_SLOT_FIRST);
  CHECK(loaded->device.calls ==
        std::vector<std::string>{"shell integer 7", "shell float 0.5"});
}

}  // namespace iv::plugin
