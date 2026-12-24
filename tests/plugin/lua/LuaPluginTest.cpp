#include <catch2/catch_test_macros.hpp>
#include <string>

#include "PluginTestSupport.h"
#include "iv/plugin/lua/LuaPlugin.h"

namespace iv::plugin {
namespace {

Manifest manifestOf(const std::string& i_id = "test",
                    const uint32_t i_api = 1U) {
  Manifest manifest;
  manifest.id = i_id;
  manifest.name = i_id;
  manifest.api = i_api;
  return manifest;
}

// A plugin with one script, panel.lua.
struct Loaded {
  TempFolder folder;
  std::unique_ptr<LuaPlugin> plugin;
};

std::unique_ptr<Loaded> load(const std::string& i_script,
                             const Limits& i_limits = {}) {
  auto loaded = std::make_unique<Loaded>();
  loaded->folder.write("panel.lua", i_script);
  loaded->plugin =
      LuaPlugin::load(manifestOf(), loaded->folder.path(), i_limits);
  return loaded;
}

std::string errorOf(const LuaPlugin& i_plugin) {
  return i_plugin.error() ? i_plugin.error()->message : std::string();
}

bool has(const std::string& i_text, const std::string& i_part) {
  return i_text.find(i_part) != std::string::npos;
}

// The cells of the card's column.
const GridLayout& columnOf(const LuaPlugin& i_plugin) {
  return std::get<GridLayout>(i_plugin.root().node);
}

template <class Node>
const Node& nodeAt(const LuaPlugin& i_plugin, const size_t i_card) {
  return std::get<Node>(columnOf(i_plugin).cells.at(i_card)->node);
}

}  // namespace

TEST_CASE("LuaPlugin: an empty script is a plugin with no cards") {
  const auto loaded = load("");
  CHECK_FALSE(loaded->plugin->error().has_value());
  CHECK(columnOf(*loaded->plugin).cells.size() == 1U);
  CHECK(columnOf(*loaded->plugin).cells.front() == nullptr);
}

TEST_CASE("LuaPlugin: IconButton has an icon, a text and a short form") {
  const auto loaded = load(R"(
    panel.add(ui.IconButton{ icon = "volume-2", text = "Vol+", key = "VOLUME_UP" })
    panel.add(ui.IconButton{ icon = "search", text = "Go", shell = "echo hi" })
    panel.add(ui.IconButton{ icon = "mic", shell = "a", onReleased = function(dev) end })
    panel.add(ui.IconButton{ icon = "mic", onPressed = function(dev) end, onReleased = function(dev) end })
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
      load("panel.add(ui.IconButton{ icon = \"mic\", key = 231 })");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  CHECK(std::get<KeyForm>(nodeAt<IconButton>(*loaded->plugin, 0U).press).code ==
        231U);
}

TEST_CASE("LuaPlugin: RotaryControl takes each form of action") {
  const auto loaded = load(R"(
    panel.add(ui.RotaryControl{
      nudges = 4, size = 120,
      center = { key = "DPAD_CENTER" },
      rotate = { cw = { shell = "cw" }, ccw = function(dev, steps) end },
      nudge = { up = { key = "DPAD_UP" }, left = function(dev, d, p) end },
    })
    panel.add(ui.RotaryControl{ rotate = function(dev, steps) end,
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
    inner:at(0, 1, ui.IconButton{ icon = "mic", text = "A" })
    local outer = ui.GridLayout{ rows = 2, cols = 1, title = "T" }
    outer:at(1, 0, inner)
    panel.add(outer)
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
    panel.add(ui.Custom{ width = 100, height = 50, draw = function(ui, dev) end,
                         release_all = function(dev) end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  const auto& custom = nodeAt<Custom>(*loaded->plugin, 0U);
  CHECK(custom.width == 100.0F);
  CHECK(custom.height == 50.0F);
  CHECK(custom.releaseAll.has_value());
}

TEST_CASE(
    "LuaPlugin: a wrong argument is an error with the file and the line") {
  const auto loaded = load("local a = 1\n\nui.IconButton{ icon = 5 }\n");
  REQUIRE(loaded->plugin->error().has_value());
  CHECK(has(errorOf(*loaded->plugin), "panel.lua:3:"));
  CHECK(has(errorOf(*loaded->plugin), "icon"));
  CHECK(has(errorOf(*loaded->plugin), "stack traceback"));
  // Off: no card.
  CHECK(columnOf(*loaded->plugin).cells.front() == nullptr);
}

TEST_CASE("LuaPlugin: an unknown icon or key is an error") {
  const auto icon = load("ui.IconButton{ icon = \"volume-3\", text = \"x\" }");
  REQUIRE(icon->plugin->error().has_value());
  CHECK(has(errorOf(*icon->plugin), "panel.lua:1:"));
  CHECK(has(errorOf(*icon->plugin), "unknown icon \"volume-3\""));
  const auto key =
      load("ui.IconButton{ icon = \"mic\", key = \"VOLUME_SIDEWAYS\" }");
  REQUIRE(key->plugin->error().has_value());
  CHECK(has(errorOf(*key->plugin), "unknown key \"VOLUME_SIDEWAYS\""));
}

TEST_CASE("LuaPlugin: a field that is not known is an error") {
  const auto loaded = load("ui.IconButton{ icon = \"mic\", txt = \"x\" }");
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
           "local g = ui.GridLayout{ rows = 1, cols = 1 } g:at(1, 0, "
           "ui.GridLayout{ rows = 1, cols = 1 })",
           "local g = ui.GridLayout{ rows = 1, cols = 1 } g:at(0, 0, 5)",
           "local g = ui.GridLayout{ rows = 1, cols = 1 } g:at(0, 0, g)",
           "local b = ui.IconButton{ icon = \"mic\" } local g = ui.GridLayout{ "
           "rows = 1, cols = 2 } g:at(0, 0, b) g:at(0, 1, b)",
           "panel.add(5)",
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
    for i = 0, 5 do g:at(0, i, ui.IconButton{ icon = "mic", text = "x" }) end
    panel.add(g)
  )");
  REQUIRE(loaded->plugin->error().has_value());
  CHECK(has(errorOf(*loaded->plugin), "panel.lua:4:"));
  CHECK(has(errorOf(*loaded->plugin), "icon button"));
}

TEST_CASE("LuaPlugin: the same component cannot be placed twice") {
  const auto loaded = load(R"(
    local b = ui.IconButton{ icon = "mic" }
    panel.add(b)
    panel.add(b)
  )");
  REQUIRE(loaded->plugin->error().has_value());
  CHECK(has(errorOf(*loaded->plugin), "panel.lua:4:"));
}

TEST_CASE("LuaPlugin: an unsafe library or function is not there") {
  const auto loaded = load(R"(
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

TEST_CASE("LuaPlugin: print goes to the log and does not fail") {
  const auto loaded = load("print('hello', 1, nil, {})");
  CHECK_FALSE(loaded->plugin->error().has_value());
}

TEST_CASE("LuaPlugin: require finds a file of the plugin's folder") {
  TempFolder folder;
  folder.write("panel.lua", R"(
    local keys = require("keys")
    local again = require("keys")
    assert(keys == again and keys.volume == "VOLUME_UP")
    panel.add(ui.IconButton{ icon = "mic", key = keys.volume })
  )");
  folder.write("keys.lua", "return { volume = 'VOLUME_UP' }");
  const auto plugin = LuaPlugin::load(manifestOf(), folder.path(), {});
  CHECK_FALSE(plugin->error().has_value());
  CHECK(std::get<KeyForm>(nodeAt<IconButton>(*plugin, 0U).press).code == 24U);
}

TEST_CASE("LuaPlugin: require refuses a name outside the folder") {
  for (const char* const name :
       {"../outside", "sub/file", "sub\\\\file", "..", "missing", ""}) {
    TempFolder folder;
    folder.write("panel.lua", std::string("require('") + name + "')");
    folder.write("sub/file.lua", "return 1");
    const auto plugin = LuaPlugin::load(manifestOf(), folder.path(), {});
    INFO(name);
    REQUIRE(plugin->error().has_value());
    CHECK(has(errorOf(*plugin), "panel.lua:1:"));
  }
}

TEST_CASE("LuaPlugin: require of a file that does not compile gives its line") {
  TempFolder folder;
  folder.write("panel.lua", "require('bad')");
  folder.write("bad.lua", "local x = 1\nlocal = 2\n");
  const auto plugin = LuaPlugin::load(manifestOf(), folder.path(), {});
  REQUIRE(plugin->error().has_value());
  CHECK(has(errorOf(*plugin), "bad.lua:2:"));
}

TEST_CASE("LuaPlugin: a compiled chunk does not load") {
  TempFolder folder;
  folder.write("panel.lua", "require('blob')");
  folder.write("blob.lua", std::string("\x1bLua\x54\x00", 6U));
  const auto plugin = LuaPlugin::load(manifestOf(), folder.path(), {});
  REQUIRE(plugin->error().has_value());
}

TEST_CASE("LuaPlugin: modules that require each other are refused") {
  TempFolder folder;
  folder.write("panel.lua", "require('a')");
  folder.write("a.lua", "require('b')");
  folder.write("b.lua", "require('a')");
  const auto plugin = LuaPlugin::load(manifestOf(), folder.path(), {});
  REQUIRE(plugin->error().has_value());
  CHECK(has(errorOf(*plugin), "require each other"));
}

TEST_CASE("LuaPlugin: too much memory stops the plugin") {
  Limits limits;
  limits.memoryBytes = uint64_t{1} << 20U;
  const auto table =
      load("local t = {} for i = 1, 1e7 do t[i] = i end", limits);
  REQUIRE(table->plugin->error().has_value());
  CHECK(has(errorOf(*table->plugin), "memory"));
  const auto text = load("local s = string.rep('x', 100000000)", limits);
  REQUIRE(text->plugin->error().has_value());
  CHECK(has(errorOf(*text->plugin), "memory"));
}

TEST_CASE("LuaPlugin: a loop that does not end stops the plugin") {
  const auto loaded = load("local n = 0\nwhile true do n = n + 1 end\n");
  REQUIRE(loaded->plugin->error().has_value());
  CHECK(has(errorOf(*loaded->plugin), "instructions"));
  CHECK(has(errorOf(*loaded->plugin), "panel.lua:2:"));
}

TEST_CASE("LuaPlugin: a short plugin uses little memory") {
  const auto loaded = load(
      "panel.add(ui.IconButton{ icon = \"mic\", text = \"x\", key = \"A\" })");
  CHECK(loaded->plugin->memoryUsed() < (uint64_t{1} << 20U));
  CHECK(loaded->plugin->memoryUsed() > 0U);
}

TEST_CASE("LuaPlugin: a newer api is refused, with a message") {
  TempFolder folder;
  folder.write("panel.lua", "panel.add(ui.IconButton{ icon = 'mic' })");
  const auto plugin = LuaPlugin::load(manifestOf("new", 3U), folder.path(), {});
  REQUIRE(plugin->error().has_value());
  CHECK(has(errorOf(*plugin), "needs plugin API 3"));
  CHECK(columnOf(*plugin).cells.front() == nullptr);
}

TEST_CASE("LuaPlugin: a missing entry file is an error") {
  TempFolder folder;
  const auto plugin = LuaPlugin::load(manifestOf(), folder.path(), {});
  REQUIRE(plugin->error().has_value());
  CHECK(has(errorOf(*plugin), "panel.lua"));
  CHECK(plugin->error()->code == base::ERROR_CODE_NOT_FOUND);
}

TEST_CASE("LuaPlugin: a function action calls dev") {
  const auto loaded = load(R"(
    panel.add(ui.IconButton{ icon = "mic", onPressed = function(dev)
      dev.key("VOLUME_UP", "down")
      dev.key(25, "up")
      dev.key("BACK")
      dev.touch("down", 0.5, 0.25, 3)
      dev.touch("up", 1, 0)
      dev.text("héllo")
      dev.shell("echo done")
    end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  const auto& button = nodeAt<IconButton>(*loaded->plugin, 0U);
  RecordingDevice device;
  loaded->plugin->call(std::get<FunctionRef>(button.press), device,
                       {CALL_KIND_PLAIN, 0, DIRECTION_UP, false});
  CHECK_FALSE(loaded->plugin->error().has_value());
  const std::vector<std::string> expected = {"key down 24",
                                             "key up 25",
                                             "key down 4",
                                             "key up 4",
                                             "touch down 0.50 0.25 3",
                                             "touch up 1.00 0.00 0",
                                             "text héllo",
                                             "shell echo done"};
  CHECK(device.calls == expected);
}

TEST_CASE("LuaPlugin: the arguments of rotate and nudge") {
  const auto loaded = load(R"(
    panel.add(ui.RotaryControl{
      rotate = function(dev, steps) dev.shell("r " .. steps) end,
      nudge = function(dev, direction, pressed)
        dev.shell(direction .. " " .. tostring(pressed))
      end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  const auto& knob = nodeAt<RotaryControl>(*loaded->plugin, 0U);
  RecordingDevice device;
  loaded->plugin->call(std::get<FunctionRef>(knob.actions.clockwise), device,
                       {CALL_KIND_ROTATE, -1, DIRECTION_UP, false});
  loaded->plugin->call(std::get<FunctionRef>(knob.actions.nudgeAll), device,
                       {CALL_KIND_NUDGE, 0, DIRECTION_DOWN_LEFT, true});
  const std::vector<std::string> expected = {"shell r -1",
                                             "shell down-left true"};
  CHECK(device.calls == expected);
}

TEST_CASE("LuaPlugin: dev.text is sent in pieces of at most 300 bytes") {
  const auto loaded = load(R"(
    panel.add(ui.IconButton{ icon = "mic", onPressed = function(dev)
      dev.text(string.rep("a", 299) .. "é" .. string.rep("b", 400))
    end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  RecordingDevice device;
  loaded->plugin->call(
      std::get<FunctionRef>(nodeAt<IconButton>(*loaded->plugin, 0U).press),
      device, {CALL_KIND_PLAIN, 0, DIRECTION_UP, false});
  REQUIRE(device.calls.size() == 3U);
  // The first piece stops before the two bytes of é: they would not fit.
  CHECK(device.calls.at(0).size() == std::string("text ").size() + 299U);
  CHECK(device.calls.at(1).size() == std::string("text ").size() + 2U + 298U);
}

TEST_CASE("LuaPlugin: a wrong argument of dev is an error with its line") {
  for (const char* const call :
       {"dev.key('NOPE')", "dev.key('A', 'sideways')",
        "dev.touch('down', 2, 0)", "dev.touch('down', 0, 0, 10)",
        "dev.touch('hold', 0, 0)", "dev.text(5)", "dev.shell('')",
        "dev.shell()"}) {
    INFO(call);
    const auto loaded = load(std::string("panel.add(ui.IconButton{ icon = "
                                         "'mic', onPressed = function(dev)\n") +
                             call + "\nend })");
    REQUIRE_FALSE(loaded->plugin->error().has_value());
    RecordingDevice device;
    loaded->plugin->call(
        std::get<FunctionRef>(nodeAt<IconButton>(*loaded->plugin, 0U).press),
        device, {CALL_KIND_PLAIN, 0, DIRECTION_UP, false});
    REQUIRE(loaded->plugin->error().has_value());
    CHECK(has(errorOf(*loaded->plugin), "panel.lua:2:"));
  }
}

TEST_CASE("LuaPlugin: an error in a function turns the plugin off") {
  const auto loaded = load(R"(
    panel.add(ui.IconButton{ icon = "mic", onPressed = function(dev)
      dev.shell("one")
      error("broken")
    end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  const FunctionRef press =
      std::get<FunctionRef>(nodeAt<IconButton>(*loaded->plugin, 0U).press);
  RecordingDevice device;
  loaded->plugin->call(press, device,
                       {CALL_KIND_PLAIN, 0, DIRECTION_UP, false});
  REQUIRE(loaded->plugin->error().has_value());
  CHECK(has(errorOf(*loaded->plugin), "panel.lua:4: broken"));
  CHECK(device.calls.size() == 1U);
  // Off: nothing runs again.
  loaded->plugin->call(press, device,
                       {CALL_KIND_PLAIN, 0, DIRECTION_UP, false});
  CHECK(device.calls.size() == 1U);
  // The tree is still there, as data.
  CHECK(std::holds_alternative<IconButton>(
      columnOf(*loaded->plugin).cells.front()->node));
}

TEST_CASE("LuaPlugin: a handler that runs too long turns the plugin off") {
  // A handler is a task: the frame's budget yields it, and it ends after the
  // task's time with no wait. The fake clock goes 1 ms at each look.
  auto ticks = std::make_shared<int64_t>(0);
  Limits limits;
  limits.taskTime = std::chrono::milliseconds(50);
  limits.clock = [ticks] {
    return TimePoint{} + std::chrono::milliseconds(++*ticks);
  };
  const auto loaded = load(R"(
    panel.add(ui.IconButton{ icon = "mic", onPressed = function(dev)
      while true do end
    end })
  )",
                           limits);
  RecordingDevice device;
  loaded->plugin->call(
      std::get<FunctionRef>(nodeAt<IconButton>(*loaded->plugin, 0U).press),
      device, {CALL_KIND_PLAIN, 0, DIRECTION_UP, false});
  CHECK_FALSE(loaded->plugin->error().has_value());
  CHECK(loaded->plugin->taskCount() == 1U);
  uint32_t frames = 0U;
  while (!loaded->plugin->error() && frames < 1000U) {
    loaded->plugin->tick(device, limits.clock() + std::chrono::milliseconds(4),
                         {.ready = true, .display = {}});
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
    panel.add(ui.IconButton{ icon = "mic", onPressed = function(dev)
      local n = 0
      for i = 1, 3000 do n = n + i end
    end })
  )",
                           limits);
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  RecordingDevice device;
  const FunctionRef press =
      std::get<FunctionRef>(nodeAt<IconButton>(*loaded->plugin, 0U).press);
  for (uint32_t index = 0U; index < 20U; ++index) {
    loaded->plugin->call(press, device,
                         {CALL_KIND_PLAIN, 0, DIRECTION_UP, false});
  }
  CHECK_FALSE(loaded->plugin->error().has_value());
}

TEST_CASE("LuaPlugin: dev is not usable at load") {
  const auto loaded = load(
      "local ok = pcall(function() return dev end)\n"
      "assert(dev == nil)");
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
    panel.add(ui.Custom{ width = 10, height = 10, draw = function(c)
      while true do end
    end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  RecordingDevice device;
  RecordingCanvas canvas;
  loaded->plugin->drawCustom(nodeAt<Custom>(*loaded->plugin, 0U), canvas,
                             device);
  REQUIRE(loaded->plugin->error().has_value());
  CHECK(has(errorOf(*loaded->plugin), "instructions"));
}

TEST_CASE("LuaPlugin: a Custom area draws with the drawing calls") {
  const auto loaded = load(R"(
    panel.add(ui.Custom{ width = 100, height = 50, draw = function(ui, dev)
      ui.line(0, 1, 2, 3, { stroke = "accent", width = 2 })
      ui.rect(1, 2, 3, 4, { fill = "raised", radius = 5 })
      ui.circle(5, 5, 4)
      ui.arc(5, 5, 4, 0, 3.14, { stroke = "focus" })
      ui.text(1, 1, "FAN", { size = "small", fill = "dim" })
      ui.icon(2, 2, "mic")
      local h = ui.hit("knob", 0, 0, 10, 10)
      local mx, my, wheel = ui.mouse()
      if h.pressed and h.hovered then dev.shell("pressed " .. mx .. " " .. my .. " " .. wheel) end
    end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  const auto& custom = nodeAt<Custom>(*loaded->plugin, 0U);
  RecordingCanvas canvas;
  canvas.next.pressed = true;
  canvas.next.hovered = true;
  RecordingDevice device;
  loaded->plugin->drawCustom(custom, canvas, device);
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  REQUIRE(canvas.calls.size() == 7U);
  CHECK(canvas.calls.at(0) == "line 0 1 2 3 12");
  CHECK(canvas.calls.at(1) == "rect 1 2 3 4 r5 fill3");
  CHECK(canvas.calls.at(4) == "text 1 1 FAN size1");
  CHECK(canvas.calls.at(6) == "hit knob");
  const std::vector<std::string> expected = {"shell pressed 3.0 4.0 1.0"};
  CHECK(device.calls == expected);
}

TEST_CASE("LuaPlugin: a wrong drawing call turns the plugin off") {
  const auto loaded = load(R"(
    panel.add(ui.Custom{ width = 10, height = 10, draw = function(ui, dev)
      ui.rect(0, 0, 5, 5, { fill = "mauve" })
    end })
  )");
  RecordingCanvas canvas;
  RecordingDevice device;
  loaded->plugin->drawCustom(nodeAt<Custom>(*loaded->plugin, 0U), canvas,
                             device);
  REQUIRE(loaded->plugin->error().has_value());
  CHECK(has(errorOf(*loaded->plugin), "panel.lua:3:"));
  CHECK(has(errorOf(*loaded->plugin), "unknown color \"mauve\""));
}

TEST_CASE("LuaPlugin: release_all of a Custom area runs with dev") {
  const auto loaded = load(R"(
    panel.add(ui.Custom{ width = 10, height = 10, draw = function(ui, dev) end,
      release_all = function(dev) dev.touch("up", 0.5, 0.5, 2) end })
    panel.add(ui.Custom{ width = 10, height = 10, draw = function(ui, dev) end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  RecordingDevice device;
  loaded->plugin->releaseCustom(nodeAt<Custom>(*loaded->plugin, 0U), device);
  loaded->plugin->releaseCustom(nodeAt<Custom>(*loaded->plugin, 1U), device);
  const std::vector<std::string> expected = {"touch up 0.50 0.50 2"};
  CHECK(device.calls == expected);
}

TEST_CASE("LuaPlugin: IconButton takes onPressed and onReleased, not press") {
  const auto loaded = load(R"(
    panel.add(ui.IconButton{ icon = "mic", press = function(dev) end })
  )");
  REQUIRE(loaded->plugin->error().has_value());
  CHECK(has(errorOf(*loaded->plugin), "unknown field \"press\""));
  const auto both = load(R"(
    panel.add(ui.IconButton{ icon = "mic", key = "A", onPressed = function(dev) end })
  )");
  REQUIRE(both->plugin->error().has_value());
  CHECK(has(errorOf(*both->plugin), "use one of key, shell and onPressed"));
  const auto notFunction = load(R"(
    panel.add(ui.IconButton{ icon = "mic", onReleased = "ls" })
  )");
  REQUIRE(notFunction->plugin->error().has_value());
  CHECK(has(errorOf(*notFunction->plugin), "onReleased must be a function"));
}

TEST_CASE("LuaPlugin: onPressed and onReleased are called with dev only") {
  const auto loaded = load(R"(
    panel.add(ui.IconButton{ icon = "mic",
      onPressed = function(...)
        if select("#", ...) ~= 1 then error("args") end
      end,
      onReleased = function(dev) dev.shell("up") end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  const auto& button = nodeAt<IconButton>(*loaded->plugin, 0U);
  RecordingDevice device;
  loaded->plugin->call(std::get<FunctionRef>(button.press), device,
                       {CALL_KIND_PLAIN, 0, DIRECTION_UP, false});
  loaded->plugin->call(std::get<FunctionRef>(button.release), device,
                       {CALL_KIND_PLAIN, 0, DIRECTION_UP, false});
  CHECK_FALSE(loaded->plugin->error().has_value());
  CHECK(device.calls == std::vector<std::string>{"shell up"});
}

TEST_CASE("LuaPlugin: the knob's center and nudge take onPressed/onReleased") {
  const auto loaded = load(R"(
    panel.add(ui.RotaryControl{
      center = { onPressed = function(dev) dev.shell("c down") end,
                 onReleased = function(dev) dev.shell("c up") end },
      nudge = { onPressed = function(dev, direction) dev.shell(direction .. " down") end,
                onReleased = function(dev, direction) dev.shell(direction .. " up") end } })
    panel.add(ui.RotaryControl{
      nudge = { up = { onReleased = function(dev, d) end }, left = { shell = "l" } } })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  const auto& knob = nodeAt<RotaryControl>(*loaded->plugin, 0U);
  const auto& center = std::get<PressedForm>(knob.actions.center);
  REQUIRE(center.pressed.has_value());
  REQUIRE(center.released.has_value());
  const auto& nudge = std::get<PressedForm>(knob.actions.nudgeAll);
  RecordingDevice device;
  loaded->plugin->call(*center.pressed, device,
                       {CALL_KIND_PLAIN, 0, DIRECTION_UP, false});
  loaded->plugin->call(*center.released, device,
                       {CALL_KIND_PLAIN, 0, DIRECTION_UP, false});
  loaded->plugin->call(*nudge.pressed, device,
                       {CALL_KIND_DIRECTION, 0, DIRECTION_UP_LEFT, false});
  loaded->plugin->call(*nudge.released, device,
                       {CALL_KIND_DIRECTION, 0, DIRECTION_UP_LEFT, false});
  const std::vector<std::string> expected = {
      "shell c down", "shell c up", "shell up-left down", "shell up-left up"};
  CHECK(device.calls == expected);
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
    panel.add(ui.RotaryControl{ rotate = { onPressed = function(dev) end } })
  )");
  REQUIRE(loaded->plugin->error().has_value());
  CHECK(has(errorOf(*loaded->plugin), "unknown field \"onPressed\""));
}

namespace {

// A plugin whose one button runs a command and keeps what comes back.
std::unique_ptr<Loaded> execPlugin() {
  return load(R"(
    panel.add(ui.IconButton{ icon = "mic", onPressed = function(dev)
      local ok, why = dev.exec("getprop x", function(output, err)
        dev.shell("got " .. tostring(output) .. " " .. tostring(err))
      end)
      dev.shell("ok " .. tostring(ok) .. " " .. tostring(why))
    end })
  )");
}

}  // namespace

TEST_CASE(
    "LuaPlugin: dev.exec returns at once, and the callback gets the output") {
  const auto loaded = execPlugin();
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  RecordingDevice device;
  loaded->plugin->call(
      std::get<FunctionRef>(nodeAt<IconButton>(*loaded->plugin, 0U).press),
      device, {CALL_KIND_PLAIN, 0, DIRECTION_UP, false});
  const std::vector<std::string> sent = {"exec getprop x", "shell ok true nil"};
  CHECK(device.calls == sent);
  device.calls.clear();
  // Another ticket is not this plugin's.
  CHECK_FALSE(loaded->plugin->finishExec({99U, EXEC_STATUS_OK, "no"}, device));
  CHECK(device.calls.empty());
  CHECK(loaded->plugin->finishExec({1U, EXEC_STATUS_OK, "line 1\n"}, device));
  CHECK(device.calls == std::vector<std::string>{"shell got line 1\n nil"});
  // Once only.
  CHECK_FALSE(
      loaded->plugin->finishExec({1U, EXEC_STATUS_OK, "again"}, device));
}

TEST_CASE("LuaPlugin: dev.exec tells why it has no output") {
  const std::pair<ExecStatus, const char*> cases[] = {
      {EXEC_STATUS_TIMEOUT, "timeout"},
      {EXEC_STATUS_NO_DEVICE, "no device"},
      {EXEC_STATUS_FAILED, "failed"}};
  for (const auto& [status, reason] : cases) {
    INFO(reason);
    const auto loaded = execPlugin();
    RecordingDevice device;
    loaded->plugin->call(
        std::get<FunctionRef>(nodeAt<IconButton>(*loaded->plugin, 0U).press),
        device, {CALL_KIND_PLAIN, 0, DIRECTION_UP, false});
    device.calls.clear();
    CHECK(loaded->plugin->finishExec({1U, status, {}}, device));
    CHECK(device.calls ==
          std::vector<std::string>{std::string("shell got nil ") + reason});
  }
}

TEST_CASE("LuaPlugin: at most 16 commands wait for an answer") {
  const auto loaded = load(R"(
    panel.add(ui.IconButton{ icon = "mic", onPressed = function(dev)
      local ok, why = dev.exec("a", function() end)
      if not ok then dev.shell("refused " .. why) end
    end })
  )");
  const FunctionRef press =
      std::get<FunctionRef>(nodeAt<IconButton>(*loaded->plugin, 0U).press);
  RecordingDevice device;
  for (uint32_t index = 0U; index < 17U; ++index) {
    loaded->plugin->call(press, device,
                         {CALL_KIND_PLAIN, 0, DIRECTION_UP, false});
  }
  CHECK_FALSE(loaded->plugin->error().has_value());
  CHECK(device.lastTicket == 16U);
  CHECK(device.calls.back() == "shell refused busy");
  // An answer frees a place.
  device.calls.clear();
  loaded->plugin->finishExec({3U, EXEC_STATUS_OK, {}}, device);
  loaded->plugin->call(press, device,
                       {CALL_KIND_PLAIN, 0, DIRECTION_UP, false});
  CHECK(device.calls == std::vector<std::string>{"exec a"});
}

TEST_CASE("LuaPlugin: a wrong call of dev.exec is an error with its line") {
  for (const char* const call :
       {"dev.exec('ls')", "dev.exec('', function() end)",
        "dev.exec(5, function() end)", "dev.exec('ls', 'no')"}) {
    INFO(call);
    const auto loaded = load(std::string("panel.add(ui.IconButton{ icon = "
                                         "'mic', onPressed = function(dev)\n") +
                             call + "\nend })");
    RecordingDevice device;
    loaded->plugin->call(
        std::get<FunctionRef>(nodeAt<IconButton>(*loaded->plugin, 0U).press),
        device, {CALL_KIND_PLAIN, 0, DIRECTION_UP, false});
    REQUIRE(loaded->plugin->error().has_value());
    CHECK(has(errorOf(*loaded->plugin), "panel.lua:2:"));
    CHECK(device.calls.empty());
  }
}

TEST_CASE("LuaPlugin: an error in an exec callback turns the plugin off") {
  const auto loaded = load(R"(
    panel.add(ui.IconButton{ icon = "mic", onPressed = function(dev)
      dev.exec("ls", function(output) error("bad " .. output) end)
    end })
  )");
  RecordingDevice device;
  loaded->plugin->call(
      std::get<FunctionRef>(nodeAt<IconButton>(*loaded->plugin, 0U).press),
      device, {CALL_KIND_PLAIN, 0, DIRECTION_UP, false});
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  CHECK(loaded->plugin->finishExec({1U, EXEC_STATUS_OK, "x"}, device));
  REQUIRE(loaded->plugin->error().has_value());
  CHECK(has(errorOf(*loaded->plugin), "bad x"));
}

TEST_CASE("LuaPlugin: Slider takes min, max and step, and starts at min") {
  const auto loaded = load(R"(
    panel.add(ui.Slider{ min = 0, max = 100, step = 5 })
    panel.add(ui.Slider{ min = 0.5, max = 2.5, step = 0.25, value = 1.1 })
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
    const auto loaded = load(std::string("panel.add(") + call + ")");
    REQUIRE(loaded->plugin->error().has_value());
    CHECK(has(errorOf(*loaded->plugin), why));
    CHECK(has(errorOf(*loaded->plugin), "panel.lua:1:"));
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
    panel.add(whole)
    panel.add(real)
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
    panel.add(s)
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
      {"ui.GridLayout{ rows = 1, cols = 1 }:getValue()", "works on a Slider"},
      {"ui.GridLayout{ rows = 1, cols = 1 }:setValue(1)", "works on a Slider"},
      {"ui.IconButton{ icon = 'mic' }:getValue()", "works on a Slider"}};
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
      onChanged = function(dev, value) dev.shell("changed " .. math.type(value) .. " " .. value) end }
    panel.add(s)
    panel.add(ui.IconButton{ icon = "mic", onPressed = function(dev)
      s:setValue(s:getValue() + 3)
      dev.shell("value " .. s:getValue())
    end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  RecordingDevice device;
  const FunctionRef press =
      std::get<FunctionRef>(nodeAt<IconButton>(*loaded->plugin, 1U).press);
  loaded->plugin->call(press, device,
                       {CALL_KIND_PLAIN, 0, DIRECTION_UP, false});
  loaded->plugin->call(press, device,
                       {CALL_KIND_PLAIN, 0, DIRECTION_UP, false});
  // setValue is the script's own change: it does not call onChanged.
  CHECK(device.calls ==
        std::vector<std::string>{"shell value 3", "shell value 6"});
  CHECK(nodeAt<Slider>(*loaded->plugin, 0U).value == 6.0);
}

TEST_CASE("LuaPlugin: onChanged gets the value, whole or not") {
  const auto loaded = load(R"(
    panel.add(ui.Slider{ min = 0, max = 10, step = 1,
      onChanged = function(dev, value) dev.shell(math.type(value) .. " " .. value) end })
    panel.add(ui.Slider{ min = 0, max = 1, step = 0.5,
      onChanged = function(dev, value) dev.shell(math.type(value) .. " " .. value) end })
  )");
  REQUIRE_FALSE(loaded->plugin->error().has_value());
  RecordingDevice device;
  CallArgs args;
  args.kind = CALL_KIND_VALUE;
  args.value = 7.0;
  args.whole = true;
  loaded->plugin->call(*nodeAt<Slider>(*loaded->plugin, 0U).onChanged, device,
                       args);
  args.value = 0.5;
  args.whole = false;
  loaded->plugin->call(*nodeAt<Slider>(*loaded->plugin, 1U).onChanged, device,
                       args);
  CHECK(device.calls ==
        std::vector<std::string>{"shell integer 7", "shell float 0.5"});
}

}  // namespace iv::plugin
