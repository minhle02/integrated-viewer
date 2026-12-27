#include <catch2/catch_test_macros.hpp>
#include <string>
#include <variant>

#include "LuaTestSupport.h"
#include "iv/plugin/lua/LuaPlugin.h"

namespace iv::plugin {
namespace {

using options::OptionValue;
using test::has;
using test::Loaded;

// The options of the tests: an integer, a number, a boolean, a string, and a
// choice.
constexpr const char* OPTIONS = R"(
plugin.registerOption{ key = "bitrate", type = "integer", default = 8,
  title = "Video bit rate", description = "Mbit/s.", min = 1, max = 40 }
plugin.registerOption{ key = "scale", type = "number", default = 1,
  title = "Scale" }
plugin.registerOption{ key = "audio", type = "boolean", default = false,
  title = "Audio" }
plugin.registerOption{ key = "folder", type = "string", default = "~/rec",
  title = "Folder" }
plugin.registerOption{ key = "output", type = "choice", default = "commands",
  title = "Output", choices = { { value = "commands", label = "Commands only" },
  "all" } }
)";

std::unique_ptr<Loaded> load(const std::string& i_more = {}) {
  return test::load(OPTIONS + i_more);
}

const std::string& lastLine(const Loaded& i_loaded) {
  return i_loaded.plugin->log().lines().back().text;
}

}  // namespace

TEST_CASE("LuaOptions: registerOption fills the registry in order") {
  const auto loaded = load();
  REQUIRE(loaded->error().empty());
  const auto& specs = loaded->plugin->registry().options;
  REQUIRE(specs.size() == 5U);
  CHECK(specs[0].key == "bitrate");
  CHECK(specs[0].kind == options::OPTION_KIND_INTEGER);
  CHECK(specs[0].fallback == OptionValue{int64_t{8}});
  CHECK(specs[0].min == 1.0);
  CHECK(specs[0].max == 40.0);
  CHECK(specs[0].description == "Mbit/s.");
  // An integer default of a number is a double.
  CHECK(specs[1].fallback == OptionValue{1.0});
  CHECK(specs[2].fallback == OptionValue{false});
  CHECK(specs[3].fallback == OptionValue{std::string("~/rec")});
  REQUIRE(specs[4].choices.size() == 2U);
  CHECK(specs[4].choices[0].label == "Commands only");
  // A plain string is a value and its label.
  CHECK(specs[4].choices[1].value == "all");
  CHECK(specs[4].choices[1].label == "all");
  CHECK(lastLine(*loaded) == "loaded: 5 options");
}

TEST_CASE("LuaOptions: a wrong registerOption is an error with the line") {
  const auto check = [](const std::string& i_script,
                        const std::string& i_part) {
    const auto loaded = test::load(i_script);
    loaded->tick();  // a task that spawned in the load runs
    INFO(loaded->error());
    CHECK(has(loaded->error(), i_part));
  };
  check(
      "\nplugin.registerOption{ key = 'a.b', type = 'boolean', default = "
      "true, title = 'A' }",
      "panel.lua:2: registerOption: the key \"a.b\"");
  check(
      "plugin.registerOption{ key = 'version', type = 'boolean', default = "
      "true, title = 'A' }",
      "not \"version\"");
  check(
      "plugin.registerOption{ key = 'a', type = 'list', default = 1, title "
      "= 'A' }",
      "the type \"list\" is not boolean");
  check("plugin.registerOption{ key = 'a', type = 'integer', title = 'A' }",
        "\"default\" is needed");
  check(
      "plugin.registerOption{ key = 'a', type = 'integer', default = 1.5, "
      "title = 'A' }",
      "the default does not fit: Must be a whole number");
  check(
      "plugin.registerOption{ key = 'a', type = 'integer', default = 50, "
      "title = 'A', max = 40 }",
      "the default does not fit: Must be at most 40");
  check(
      "plugin.registerOption{ key = 'a', type = 'integer', default = 5, "
      "title = 'A', min = 9, max = 3 }",
      "min must not be over max");
  check(
      "plugin.registerOption{ key = 'a', type = 'string', default = 'x', "
      "title = 'A', min = 1 }",
      "min and max are only for an integer or a number");
  check(
      "plugin.registerOption{ key = 'a', type = 'string', default = 'x', "
      "title = 'A', choices = { 'x' } }",
      "choices are only for a choice");
  check(
      "plugin.registerOption{ key = 'a', type = 'choice', default = 'x', "
      "title = 'A' }",
      "a choice needs choices");
  check("plugin.registerOption{ key = 'a', type = 'boolean', default = true }",
        "an option needs a title");
  check(
      "plugin.registerOption{ key = 'a', type = 'boolean', default = true, "
      "title = 'A', colour = 1 }",
      "unknown field \"colour\"");
  check(
      "plugin.registerOption{ key = 'a', type = 'boolean', default = true, "
      "title = 'A' }\n"
      "plugin.registerOption{ key = 'a', type = 'boolean', default = true, "
      "title = 'B' }",
      "panel.lua:2: registerOption: the key \"a\" is there twice");
  check(
      "task.spawn(function() plugin.registerOption{ key = 'a', type = "
      "'boolean', default = true, title = 'A' } end)",
      "works while the plugin loads only");
}

TEST_CASE("LuaOptions: at most 200 options") {
  const auto loaded = test::load(R"(
for i = 1, 201 do
  plugin.registerOption{ key = "k" .. i, type = "boolean", default = true,
    title = "K" }
end)");
  CHECK(has(loaded->error(), "panel.lua:3: a plugin has at most 200 options"));
}

TEST_CASE("LuaOptions: get gives the default, set keeps a value") {
  const auto loaded = load(R"(
task.spawn(function()
  assert(options.get("bitrate") == 8)
  assert(math.type(options.get("bitrate")) == "integer")
  assert(math.type(options.get("scale")) == "float")
  assert(options.get("output") == "commands")
  assert(options.set("bitrate", 12) == true)
  assert(options.get("bitrate") == 12)
  assert(options.set("scale", 2) == true)
  assert(options.get("scale") == 2.0)
  local ok, reason, message = options.set("bitrate", 99)
  assert(ok == nil and reason == "invalid" and
         message == "Must be from 1 to 40")
  ok, reason = options.set("output", "none")
  assert(ok == nil and reason == "invalid")
  ok, reason = options.set("audio", 1)
  assert(ok == nil and reason == "invalid")
  print("done")
end)
)");
  loaded->tick();
  REQUIRE(loaded->error().empty());
  CHECK(lastLine(*loaded) == "done");
  CHECK(loaded->options.read({"tasks", "bitrate"}) == OptionValue{int64_t{12}});
  CHECK(loaded->plugin->option("bitrate") == OptionValue{int64_t{12}});
  CHECK(loaded->plugin->option("scale") == OptionValue{2.0});
  CHECK_FALSE(loaded->plugin->option("nothing").has_value());
}

TEST_CASE("LuaOptions: a set to the default removes the key") {
  const auto loaded = load();
  REQUIRE(loaded->plugin->setOption("bitrate", int64_t{12}));
  CHECK(loaded->options.read({"tasks", "bitrate"}).has_value());
  REQUIRE(loaded->plugin->setOption("bitrate", int64_t{8}));
  CHECK_FALSE(loaded->options.read({"tasks", "bitrate"}).has_value());

  REQUIRE(loaded->plugin->setOption("bitrate", int64_t{20}));
  loaded->plugin->resetOption("bitrate");
  CHECK_FALSE(loaded->options.read({"tasks", "bitrate"}).has_value());
  CHECK(loaded->plugin->option("bitrate") == OptionValue{int64_t{8}});

  CHECK(loaded->plugin->setOption("bitrate", int64_t{0}).error() ==
        "Must be from 1 to 40");
  CHECK(loaded->plugin->setOption("nothing", true).error() == "No such option");
}

TEST_CASE("LuaOptions: a kept value that does not fit gives the default") {
  const auto loaded = load();
  REQUIRE(loaded->options.write({"tasks", "bitrate"}, int64_t{99}));
  REQUIRE(loaded->options.write({"tasks", "output"}, std::string("gone")));
  REQUIRE(loaded->options.write({"tasks", "audio"}, std::string("yes")));
  // An integer that a number gets is a double.
  REQUIRE(loaded->options.write({"tasks", "scale"}, int64_t{3}));
  CHECK(loaded->plugin->option("bitrate") == OptionValue{int64_t{8}});
  CHECK(loaded->plugin->option("output") ==
        OptionValue{std::string("commands")});
  CHECK(loaded->plugin->option("audio") == OptionValue{false});
  CHECK(loaded->plugin->option("scale") == OptionValue{3.0});
}

TEST_CASE("LuaOptions: get and set do not work in the load") {
  CHECK(has(load("options.get('bitrate')")->error(),
            "options.get works in a task or a draw function, not in the load"));
  CHECK(has(load("options.set('bitrate', 3)")->error(),
            "options.set works in a task"));
  const auto unknown = load("task.spawn(function() options.get('x') end)");
  unknown->tick();
  CHECK(has(unknown->error(), "options.get: the plugin has no option \"x\""));
  const auto wrong =
      load("task.spawn(function() options.set('bitrate', {}) end)");
  wrong->tick();
  CHECK(has(wrong->error(),
            "options.set: the value must be a boolean, a number or a string"));
}

TEST_CASE("LuaOptions: onChanged runs for a change, set does not call it") {
  const auto loaded = load(R"(
options.onChanged(function(key, value)
  print("changed " .. key .. " " .. tostring(value))
end)
task.spawn(function() options.set("bitrate", 30) end)
)");
  loaded->tick();
  REQUIRE(loaded->error().empty());
  CHECK(lastLine(*loaded) == "loaded: 5 options");

  loaded->plugin->optionChanged("bitrate", int64_t{12});
  CHECK(lastLine(*loaded) == "changed bitrate 12");
  loaded->plugin->optionChanged("audio", true);
  CHECK(lastLine(*loaded) == "changed audio true");
}

TEST_CASE("LuaOptions: onChanged can wait, and nil stops it") {
  const auto loaded = load(R"(
options.onChanged(function(key)
  task.sleep(10)
  print("after " .. key)
  options.onChanged(nil)
end)
)");
  loaded->plugin->optionChanged("audio", true);
  CHECK(loaded->plugin->taskCount() == 1U);
  loaded->clock.advance(test::milliseconds(20));
  loaded->tick();
  CHECK(lastLine(*loaded) == "after audio");
  loaded->plugin->optionChanged("audio", false);
  CHECK(loaded->plugin->taskCount() == 0U);
  CHECK(lastLine(*loaded) == "after audio");
}

TEST_CASE("LuaOptions: an error in onChanged stops the plugin") {
  const auto loaded = load("options.onChanged(function() error('bad') end)");
  loaded->plugin->optionChanged("audio", true);
  CHECK(has(loaded->error(), "bad"));
  CHECK(loaded->plugin->log().lines().back().level == PLUGIN_LOG_LEVEL_ERROR);
}

}  // namespace iv::plugin
