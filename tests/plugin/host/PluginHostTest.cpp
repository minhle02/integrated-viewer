#include <catch2/catch_test_macros.hpp>
#include <string>

#include "PluginTestSupport.h"
#include "iv/plugin/host/PluginHost.h"

namespace iv::plugin {
namespace {

// A plugin in a folder: its manifest, and a script with one button.
void writePlugin(const TempFolder& i_root, const std::string& i_folder,
                 const std::string& i_id,
                 const std::string& i_script =
                     "panel.add(ui.IconButton{ icon = 'mic', text = 'x' })",
                 const uint32_t i_api = 1U) {
  i_root.write(i_folder + "/plugin.toml",
               "id = \"" + i_id + "\"\nname = \"Plugin " + i_id +
                   "\"\napi = " + std::to_string(i_api) + "\n");
  i_root.write(i_folder + "/panel.lua", i_script);
}

std::vector<std::string> idsOf(const PluginHost& i_host) {
  std::vector<std::string> ids;
  for (const auto& plugin : i_host.plugins()) {
    ids.push_back(plugin->manifest().id);
  }
  return ids;
}

}  // namespace

TEST_CASE("PluginHost: each folder with a plugin.toml is a plugin, by name") {
  TempFolder root;
  writePlugin(root, "b", "bee");
  writePlugin(root, "a", "ay");
  root.write("notes/readme.txt", "no plugin here");
  const PluginHost host({root.path()});
  CHECK(idsOf(host) == std::vector<std::string>{"ay", "bee"});
  CHECK_FALSE(host.plugins()[0]->error().has_value());
  CHECK(host.plugins()[0]->manifest().name == "Plugin ay");
}

TEST_CASE("PluginHost: a folder that is not there has no plugins") {
  TempFolder root;
  const PluginHost host({root.path() / "missing"});
  CHECK(host.plugins().empty());
}

TEST_CASE("PluginHost: a plugin of a later folder replaces one with its id") {
  TempFolder builtin;
  TempFolder user;
  writePlugin(builtin, "aaos", "aaos");
  writePlugin(builtin, "other", "other");
  writePlugin(user, "mine", "aaos",
              "panel.add(ui.IconButton{ icon = 'mic', text = 'mine' })");
  writePlugin(user, "extra", "extra");
  const PluginHost host({builtin.path(), user.path()});
  // The replaced plugin keeps its place.
  CHECK(idsOf(host) == std::vector<std::string>{"aaos", "other", "extra"});
  const auto& button = std::get<IconButton>(
      std::get<GridLayout>(host.plugins()[0]->root().node).cells[0]->node);
  CHECK(button.text == "mine");
}

TEST_CASE("PluginHost: a broken plugin is in the list and the others load") {
  TempFolder root;
  writePlugin(root, "a-good", "good");
  writePlugin(root, "b-script", "script", "this is not lua");
  root.write("c-manifest/plugin.toml", "api = 1\n");
  root.write("c-manifest/panel.lua", "");
  root.write("d-noentry/plugin.toml", "id = \"noentry\"\napi = 1\n");
  root.write("e-newer/plugin.toml", "id = \"newer\"\napi = 9\n");
  root.write("e-newer/panel.lua", "");
  const PluginHost host({root.path()});
  REQUIRE(host.plugins().size() == 5U);
  CHECK_FALSE(host.plugins()[0]->error().has_value());
  CHECK(host.plugins()[1]->error().has_value());
  REQUIRE(host.plugins()[2]->error().has_value());
  // A bad manifest is named by its folder.
  CHECK(host.plugins()[2]->manifest().id == "c-manifest");
  CHECK(host.plugins()[2]->error()->message.find("id is missing") !=
        std::string::npos);
  CHECK(host.plugins()[3]->error().has_value());
  CHECK(host.plugins()[4]->error()->message.find("needs plugin API 9") !=
        std::string::npos);
}

TEST_CASE("PluginHost: reload reads the folders again") {
  TempFolder root;
  writePlugin(root, "one", "one");
  PluginHost host({root.path()});
  RecordingDevice device;
  const uint64_t first = host.generation();
  REQUIRE(host.plugins().size() == 1U);
  writePlugin(root, "two", "two");
  writePlugin(root, "one", "one", "error('now broken')");
  host.reload(device);
  CHECK(host.generation() != first);
  REQUIRE(host.plugins().size() == 2U);
  CHECK(host.plugins()[0]->error().has_value());
  CHECK_FALSE(host.plugins()[1]->error().has_value());
  // And back to a good plugin.
  writePlugin(root, "one", "one");
  host.reload(device);
  CHECK_FALSE(host.plugins()[0]->error().has_value());
}

TEST_CASE("PluginHost: tick runs the tasks of each plugin and says when next") {
  TempFolder root;
  writePlugin(root, "a", "a", R"(
    task.spawn(function()
      local out = dev.exec("getprop a")
      dev.shell("a got " .. out)
    end)
  )",
              2U);
  writePlugin(root, "b", "b", R"(
    task.spawn(function()
      task.sleep(30)
      dev.shell("b woke")
    end)
  )",
              2U);
  auto now = std::make_shared<TimePoint>();
  Limits limits;
  limits.clock = [now] { return *now; };
  PluginHost host({root.path()}, limits);
  RecordingDevice device;
  CHECK(host.nextWake() == std::chrono::milliseconds(0));
  host.tick(device, {.ready = true, .display = {}});
  CHECK(device.calls == std::vector<std::string>{"exec getprop a"});
  CHECK(host.nextWake() == std::chrono::milliseconds(30));
  // The answer of a command reaches the task that waits for it.
  device.answers.push_back({1U, EXEC_STATUS_OK, "yes"});
  host.tick(device, {.ready = true, .display = {}});
  CHECK(device.calls ==
        std::vector<std::string>{"exec getprop a", "shell a got yes"});
  *now += std::chrono::milliseconds(29);
  CHECK(host.nextWake() == std::chrono::milliseconds(1));
  *now += std::chrono::milliseconds(1);
  host.tick(device, {.ready = true, .display = {}});
  CHECK(device.calls.back() == "shell b woke");
  CHECK_FALSE(host.nextWake().has_value());
}

TEST_CASE("PluginHost: an answer that no plugin waits for is dropped") {
  TempFolder root;
  writePlugin(root, "a", "a");
  PluginHost host({root.path()});
  RecordingDevice device;
  device.answers.push_back({77U, EXEC_STATUS_OK, "lost"});
  host.tick(device, {.ready = true, .display = {}});
  CHECK(device.answers.empty());
  CHECK(device.calls.empty());
}

TEST_CASE("PluginHost: reload ends the tasks of the old plugins") {
  TempFolder root;
  writePlugin(root, "a", "a", R"(
    task.spawn(function() task.sleep(1000) end)
  )",
              2U);
  PluginHost host({root.path()});
  RecordingDevice device;
  host.tick(device, {.ready = true, .display = {}});
  REQUIRE(host.plugins()[0]->taskCount() == 1U);
  host.reload(device);
  // The new plugin has its own task, which has not run yet.
  CHECK(host.plugins()[0]->taskCount() == 1U);
  CHECK(host.nextWake() == std::chrono::milliseconds(0));
}

TEST_CASE("PluginHost: each plugin has its fingers, which a reload releases") {
  TempFolder root;
  const std::string script = R"(
    task.spawn(function() dev.touch("down", 0, 0, 2) end)
  )";
  writePlugin(root, "a", "a", script, 2U);
  writePlugin(root, "b", "b", script, 2U);
  PluginHost host({root.path()});
  RecordingDevice device;
  host.tick(device, {.ready = true, .display = {100U, 100U}});
  CHECK(device.calls == std::vector<std::string>{"touch down 0.00 0.00 2",
                                                 "touch down 0.00 0.00 12"});
  device.calls.clear();
  host.reload(device);
  CHECK(device.calls == std::vector<std::string>{"touch up 0.00 0.00 2",
                                                 "touch up 0.00 0.00 12"});
}

TEST_CASE("PluginHost: the input goes to the watchers or to the capture") {
  TempFolder root;
  writePlugin(root, "a", "a", R"(
    overlay.onInput(function(e) dev.shell("a " .. e.kind) end)
  )",
              2U);
  writePlugin(root, "b", "b", R"(
    overlay.onInput(function(e) dev.shell("b " .. e.kind) end)
    task.spawn(function()
      task.sleep(10)
      local cap = overlay.capture()
      local e = cap:next()
      dev.shell("b took " .. e.kind)
    end)
  )",
              2U);
  writePlugin(root, "old", "old", "assert(overlay == nil)");
  auto now = std::make_shared<TimePoint>();
  Limits limits;
  limits.clock = [now] { return *now; };
  PluginHost host({root.path()}, limits);
  RecordingDevice device;
  const TickInput input{.ready = true, .display = {100U, 100U}};
  host.tick(device, input);
  CHECK_FALSE(
      host.pointer({POINTER_KIND_PRESS, 1.0F, 1.0F, 0.0F}, 4.0F, device));
  CHECK(device.calls ==
        std::vector<std::string>{"shell a press", "shell b press"});
  device.calls.clear();
  host.pointer({POINTER_KIND_RELEASE, 1.0F, 1.0F, 0.0F}, 4.0F, device);
  device.calls.clear();
  *now += std::chrono::milliseconds(10);
  host.tick(device, input);
  REQUIRE(host.scene().capture().has_value());
  // The capture takes it: no one watches it.
  CHECK(host.pointer({POINTER_KIND_PRESS, 1.0F, 1.0F, 0.0F}, 4.0F, device));
  host.tick(device, input);
  CHECK(device.calls == std::vector<std::string>{"shell b took press"});
}

TEST_CASE("PluginHost: a hidden overlay has no watch and no capture") {
  TempFolder root;
  writePlugin(root, "a", "a", R"(
    overlay.onInput(function(e) dev.shell("seen") end)
  )",
              2U);
  PluginHost host({root.path()});
  RecordingDevice device;
  host.scene().setShown(false);
  CHECK_FALSE(
      host.pointer({POINTER_KIND_HOVER, 1.0F, 1.0F, 0.0F}, 4.0F, device));
  CHECK(device.calls.empty());
}

TEST_CASE("PluginHost: a new display size clears the shapes and is told") {
  TempFolder root;
  writePlugin(root, "a", "a", R"(
    overlay.rect(0, 0, 1, 1)
    overlay.onResize(function(w, h) overlay.text(0, 0, w .. "x" .. h) end)
  )",
              2U);
  PluginHost host({root.path()});
  RecordingDevice device;
  REQUIRE(host.scene().drawing(0U).shapes.size() == 1U);
  host.tick(device, {.ready = true, .display = {1080U, 2400U}});
  REQUIRE(host.scene().drawing(0U).shapes.size() == 1U);
  CHECK(host.scene().drawing(0U).shapes[0].text == "1080x2400");
  // No picture, then the same size again: nothing changes.
  host.tick(device, {.ready = false, .display = {}});
  host.tick(device, {.ready = true, .display = {1080U, 2400U}});
  CHECK(host.scene().drawing(0U).shapes.size() == 1U);
  host.tick(device, {.ready = true, .display = {2400U, 1080U}});
  REQUIRE(host.scene().drawing(0U).shapes.size() == 1U);
  CHECK(host.scene().drawing(0U).shapes[0].text == "2400x1080");
}

TEST_CASE("PluginHost: the end of the mirror ends a capture: no device") {
  TempFolder root;
  writePlugin(root, "a", "a", R"(
    task.spawn(function()
      local cap = overlay.capture()
      local e, why = cap:next()
      dev.shell(why)
    end)
  )",
              2U);
  PluginHost host({root.path()});
  RecordingDevice device;
  host.tick(device, {.ready = true, .display = {10U, 10U}});
  REQUIRE(host.scene().capture().has_value());
  host.tick(device, {.ready = false, .display = {10U, 10U}});
  host.tick(device, {.ready = false, .display = {10U, 10U}});
  CHECK(device.calls == std::vector<std::string>{"shell no device"});
}

}  // namespace iv::plugin
