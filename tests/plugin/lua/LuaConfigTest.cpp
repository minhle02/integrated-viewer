#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "LuaTestSupport.h"

namespace iv::plugin {
namespace {

using test::has;
using test::Loaded;

struct FakeConfig final : ConfigAccess {
  std::string now = "format = 1\n";
  std::vector<ApplyRequest> requests;

  std::string text() override { return now; }
  uint64_t apply(ApplyRequest i_request) override {
    requests.push_back(std::move(i_request));
    return requests.size();
  }
};

struct FakePicker final : FilePicker {
  std::shared_ptr<PickJob> job = std::make_shared<PickJob>();
  std::shared_ptr<PickJob> pick() override { return job; }
};

using Lines = std::vector<std::string>;

// What the plugin printed: the log without the line of its load.
Lines printedBy(const LuaPlugin& i_plugin) {
  Lines lines;
  for (const PluginLogLine& line : i_plugin.log().lines()) {
    if (line.level == PLUGIN_LOG_LEVEL_INFO &&
        !line.text.starts_with("loaded: ")) {
      lines.push_back(line.text);
    }
  }
  return lines;
}

// A plugin with these ports, after its first frame.
struct Ran {
  FakeConfig config;
  FakePicker picker;
  std::unique_ptr<Loaded> loaded;

  explicit Ran(const std::string& i_script) : loaded(test::load(i_script)) {
    loaded->device.channels().config = &config;
    loaded->device.channels().files = &picker;
    loaded->tick(false);
  }
  Lines printed() const { return printedBy(*loaded->plugin); }
};

std::string onStart(const std::string& i_body) {
  return "plugin.onStart(function()\n" + i_body + "\nend)\n";
}

}  // namespace

TEST_CASE("Lua config: onStart runs once, at the first frame") {
  Ran ran(onStart("print('started')"));
  ran.loaded->tick(false);
  ran.loaded->tick(false);
  CHECK(ran.loaded->error().empty());
  CHECK(ran.printed() == Lines{"started"});
}

TEST_CASE("Lua config: a second onStart is an error") {
  const Ran ran(
      "plugin.onStart(function() end)\nplugin.onStart(function() end)\n");
  CHECK(has(ran.loaded->error(), "plugin.onStart was called already"));
}

TEST_CASE("Lua config: get gives the text of the app") {
  const Ran ran(onStart("print(config.get())"));
  // The text ends in a new line, so the log has two lines.
  CHECK(ran.printed() == Lines{"format = 1", ""});
}

TEST_CASE("Lua config: the calls work only in a task") {
  CHECK(has(Ran("config.get()").loaded->error(), "works only in a task"));
  CHECK(
      has(Ran("config.apply('format = 1')").loaded->error(), "only in a task"));
  CHECK(has(Ran("storage.set('a', 1)").loaded->error(), "only in a task"));
  CHECK(has(Ran("storage.get('a')").loaded->error(), "only in a task"));
  CHECK(has(Ran("dialog.pickFile()").loaded->error(), "only in a task"));
}

TEST_CASE("Lua config: apply waits for the answer") {
  Ran ran(onStart(
      "local ok, skipped = config.apply('new text', {replaceAll = true})\n"
      "print(tostring(ok), #skipped, skipped[1])"));
  REQUIRE(ran.config.requests.size() == 1U);
  CHECK(ran.config.requests[0].plugin == "tasks");
  CHECK(ran.config.requests[0].text == "new text");
  CHECK(ran.config.requests[0].replaceAll);
  ran.loaded->tick(false);
  CHECK(ran.printed().empty());
  CHECK(ran.loaded->plugin->finishApply(
      {.ticket = 1U, .plugin = "tasks", .skipped = {"a part"}}));
  ran.loaded->tick(false);
  CHECK(ran.loaded->error().empty());
  CHECK(ran.printed() == Lines{"true\t1\ta part"});
}

TEST_CASE("Lua config: apply gives the error") {
  Ran ran(onStart("print(config.apply('bad'))"));
  REQUIRE(ran.config.requests.size() == 1U);
  CHECK_FALSE(ran.config.requests[0].replaceAll);
  CHECK(ran.loaded->plugin->finishApply(
      {.ticket = 1U, .plugin = "tasks", .error = "line 1: no"}));
  ran.loaded->tick(false);
  CHECK(ran.printed() == Lines{"nil\tline 1: no"});
}

TEST_CASE("Lua config: apply refuses wrong options") {
  CHECK(has(Ran(onStart("config.apply('t', {replace = true})")).loaded->error(),
            "unknown field"));
  CHECK(has(Ran(onStart("config.apply('t', {replaceAll = 1})")).loaded->error(),
            "must be a boolean"));
}

TEST_CASE("Lua config: without access, the calls give a reason") {
  const auto loaded =
      test::load(onStart("print(config.get())\nprint(config.apply('t'))\n"
                         "print(dialog.pickFile())"));
  loaded->tick(false);
  CHECK(printedBy(*loaded->plugin) == Lines{"nil\tno configuration",
                                            "nil\tno configuration",
                                            "nil\tno file chooser"});
}

TEST_CASE("Lua config: a pick waits, and gives the content and the name") {
  Ran ran(onStart("print(dialog.pickFile())"));
  ran.loaded->tick(false);
  CHECK(ran.printed().empty());
  ran.picker.job->content = "hello";
  ran.picker.job->name = "a.toml";
  ran.picker.job->done = true;
  ran.loaded->tick(false);
  CHECK(ran.printed() == Lines{"hello\ta.toml"});
}

TEST_CASE("Lua config: a pick that fails gives the reason") {
  Ran ran(onStart("print(dialog.pickFile())"));
  ran.picker.job->error = "cancelled";
  ran.picker.job->done = true;
  ran.loaded->tick(false);
  CHECK(ran.printed() == Lines{"nil\tcancelled"});
}

TEST_CASE("Lua config: storage keeps each type, and nil removes") {
  const Ran ran(
      onStart("storage.set('b', true)\nstorage.set('i', 3)\n"
              "storage.set('n', 1.5)\nstorage.set('s', 'text')\n"
              "print(storage.get('b'), math.type(storage.get('i')),\n"
              "      storage.get('n'), storage.get('s'), storage.get('none'))\n"
              "print(storage.set('s', nil), storage.get('s'))"));
  CHECK(ran.loaded->error().empty());
  CHECK(ran.printed() == Lines{"true\tinteger\t1.5\ttext\tnil", "true\tnil"});
  CHECK_FALSE(ran.loaded->options.read({.part = "tasks", .key = "b"}));
}

TEST_CASE("Lua config: storage refuses another type of value") {
  CHECK(has(Ran(onStart("storage.set('a', {})")).loaded->error(),
            "the value must be"));
  CHECK(has(Ran(onStart("storage.set('a')")).loaded->error(),
            "the value must be"));
}

TEST_CASE("Lua config: onChanged hears a new text, not the first") {
  Ran ran("config.onChanged(function() print(config.get()) end)");
  LuaPlugin& plugin = *ran.loaded->plugin;
  CHECK(plugin.listensConfig());
  CHECK(plugin.needsConfigText());
  plugin.seeConfig("one");
  CHECK_FALSE(plugin.needsConfigText());
  plugin.configChanged("one");
  CHECK(ran.printed().empty());
  ran.config.now = "two";
  plugin.configChanged("two");
  CHECK(ran.printed() == Lines{"two"});
}

TEST_CASE("Lua config: a plugin does not hear of its own change") {
  Ran ran("config.onChanged(function() print('changed') end)");
  LuaPlugin& plugin = *ran.loaded->plugin;
  plugin.seeConfig("one");
  CHECK(plugin.finishApply(
      {.ticket = 1U, .plugin = "tasks", .before = "one", .after = "two"}));
  plugin.configChanged("two");
  CHECK(ran.printed().empty());
  // A change that it had not seen, from before its own, it does hear of.
  CHECK(plugin.finishApply(
      {.ticket = 2U, .plugin = "tasks", .before = "user", .after = "three"}));
  plugin.configChanged("three");
  CHECK(ran.printed() == Lines{"changed"});
}

TEST_CASE("Lua config: the answer of another plugin is not taken") {
  Ran ran("config.onChanged(function() end)");
  CHECK_FALSE(
      ran.loaded->plugin->finishApply({.ticket = 1U, .plugin = "other"}));
}

}  // namespace iv::plugin
