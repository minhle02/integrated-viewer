#include <catch2/catch_test_macros.hpp>
#include <string>

#include "MemoryKvBackend.h"
#include "PluginTestSupport.h"
#include "ZipOf.h"
#include "iv/kvstorage/Store.h"
#include "iv/plugin/host/PluginHost.h"
#include "support/Required.h"

namespace iv::plugin {
namespace {

using Calls = std::vector<std::string>;

// The script of a plugin with a card of one button.
constexpr const char* BUTTON_CARD = R"(
  plugin.registerMirrorPluginCard{ build = function(card)
    card:add(ui.IconButton{ icon = 'mic', text = 'x' })
  end }
)";

// A plugin in a folder of the root.
struct PluginFiles {
  std::string folder;
  std::string name;
  std::string script = BUTTON_CARD;  // its entry point
};

void writePlugin(const TempFolder& i_root, const PluginFiles& i_plugin) {
  i_root.write(
      i_plugin.folder + "/plugin.toml",
      "name = \"" + i_plugin.name + "\"\ntitle = \"Plugin " + i_plugin.name +
          "\"\nentry_point = \"panel.lua\"\nfiles = [\"panel.lua\"]\n");
  i_root.write(i_plugin.folder + "/panel.lua", i_plugin.script);
}

std::vector<std::string> namesOf(const PluginHost& i_host) {
  std::vector<std::string> names;
  for (const auto& plugin : i_host.plugins()) {
    names.push_back(plugin->manifest().name);
  }
  return names;
}

// A host whose channels are those of the device.
void connect(PluginHost& o_host, RecordingDevice& o_device) {
  o_host.setAdbDeviceChannel(&o_device.adb());
  o_host.setScrcpyChannel(MIRROR_SLOT_FIRST,
                          &o_device.scrcpy(MIRROR_SLOT_FIRST));
  o_host.setScrcpyChannel(MIRROR_SLOT_SECOND,
                          &o_device.scrcpy(MIRROR_SLOT_SECOND));
}

}  // namespace

TEST_CASE("PluginHost: each folder with a plugin.toml is a plugin, by name") {
  const TempFolder root;
  writePlugin(root, {.folder = "b", .name = "bee"});
  writePlugin(root, {.folder = "a", .name = "ay"});
  root.write("notes/readme.txt", "no plugin here");
  const PluginHost host({root.path()});
  CHECK(namesOf(host) == std::vector<std::string>{"ay", "bee"});
  CHECK_FALSE(host.plugins()[0]->error().has_value());
  CHECK(host.plugins()[0]->manifest().title == "Plugin ay");
}

TEST_CASE("PluginHost: a folder that is not there has no plugins") {
  const TempFolder root;
  const PluginHost host({root.path() / "missing"});
  CHECK(host.plugins().empty());
}

TEST_CASE("PluginHost: a plugin of a later folder replaces one with its name") {
  const TempFolder builtin;
  const TempFolder user;
  writePlugin(builtin, {.folder = "aaos", .name = "aaos"});
  writePlugin(builtin, {.folder = "other", .name = "other"});
  writePlugin(user, {.folder = "mine", .name = "aaos", .script = R"(
    plugin.registerMirrorPluginCard{ build = function(card)
      card:add(ui.IconButton{ icon = 'mic', text = 'mine' })
    end }
  )"});
  writePlugin(user, {.folder = "extra", .name = "extra"});
  RecordingDevice device;  // outlives the host
  PluginHost host({builtin.path(), user.path()});
  connect(host, device);
  host.tick();
  // The replaced plugin keeps its place.
  CHECK(namesOf(host) == std::vector<std::string>{"aaos", "other", "extra"});
  const Component* const tree = host.plugins()[0]->cardTree(MIRROR_SLOT_FIRST);
  REQUIRE(tree != nullptr);
  const auto& button =
      std::get<IconButton>(std::get<GridLayout>(tree->node).cells.at(0U)->node);
  CHECK(button.text == "mine");
}

TEST_CASE("PluginHost: a broken plugin is in the list and the others load") {
  const TempFolder root;
  writePlugin(root, {.folder = "a-good", .name = "good"});
  writePlugin(
      root,
      {.folder = "b-script", .name = "script", .script = "this is not lua"});
  root.write("c-manifest/plugin.toml", "title = \"No name\"\n");
  root.write("c-manifest/panel.lua", "");
  root.write("d-noentry/plugin.toml",
             "name = \"noentry\"\nentry_point = \"panel.lua\"\n"
             "files = [\"panel.lua\"]\n");
  root.write("e-old/plugin.toml", "id = \"old\"\napi = 2\n");
  const PluginHost host({root.path()});
  REQUIRE(host.plugins().size() == 5U);
  CHECK_FALSE(host.plugins()[0]->error().has_value());
  CHECK(host.plugins()[1]->error().has_value());
  REQUIRE(host.plugins()[2]->error().has_value());
  // A bad manifest is named by its folder.
  CHECK(host.plugins()[2]->manifest().name == "c-manifest");
  CHECK(host.plugins()[2]->manifest().title == "c-manifest");
  CHECK(testsupport::Required::of(host.plugins()[2]->error())
            .message.find("name is missing") != std::string::npos);
  CHECK(host.plugins()[3]->error().has_value());
  REQUIRE(host.plugins()[4]->error().has_value());
  CHECK(testsupport::Required::of(host.plugins()[4]->error())
            .message.find("\"id\" is gone") != std::string::npos);
}

TEST_CASE("PluginHost: reload reads the folders again") {
  const TempFolder root;
  writePlugin(root, {.folder = "one", .name = "one"});
  PluginHost host({root.path()});
  const uint64_t first = host.generation();
  REQUIRE(host.plugins().size() == 1U);
  writePlugin(root, {.folder = "two", .name = "two"});
  writePlugin(
      root, {.folder = "one", .name = "one", .script = "error('now broken')"});
  host.reload();
  CHECK(host.generation() != first);
  REQUIRE(host.plugins().size() == 2U);
  CHECK(host.plugins()[0]->error().has_value());
  CHECK_FALSE(host.plugins()[1]->error().has_value());
  // And back to a good plugin.
  writePlugin(root, {.folder = "one", .name = "one"});
  host.reload();
  CHECK_FALSE(host.plugins()[0]->error().has_value());
}

TEST_CASE("PluginHost: tick runs the tasks of each plugin and says when next") {
  const TempFolder root;
  writePlugin(root, {.folder = "a", .name = "a", .script = R"(
    task.spawn(function()
      local out = adbDeviceChannel.exec("getprop a")
      adbDeviceChannel.shell("a got " .. out)
    end)
  )"});
  writePlugin(root, {.folder = "b", .name = "b", .script = R"(
    task.spawn(function()
      task.sleep(30)
      adbDeviceChannel.shell("b woke")
    end)
  )"});
  const auto now = std::make_shared<TimePoint>();
  Limits limits;
  limits.clock = [now] { return *now; };
  RecordingDevice device;  // outlives the host
  PluginHost host({root.path()}, limits);
  connect(host, device);
  CHECK(host.nextWake() == std::chrono::milliseconds(0));
  host.tick();
  CHECK(device.calls == Calls{"exec getprop a"});
  CHECK(host.nextWake() == std::chrono::milliseconds(30));
  // The answer of a command reaches the task that waits for it.
  device.answers.push_back({1U, EXEC_STATUS_OK, "yes"});
  host.tick();
  CHECK(device.calls == Calls{"exec getprop a", "shell a got yes"});
  *now += std::chrono::milliseconds(29);
  CHECK(host.nextWake() == std::chrono::milliseconds(1));
  *now += std::chrono::milliseconds(1);
  host.tick();
  CHECK(device.calls.back() == "shell b woke");
  CHECK_FALSE(host.nextWake().has_value());
}

TEST_CASE("PluginHost: with no channels, a command gets no device") {
  const TempFolder root;
  writePlugin(root, {.folder = "a", .name = "a", .script = R"(
    task.spawn(function()
      local out, why = adbDeviceChannel.exec("getprop a")
      error("got " .. tostring(out) .. " " .. why)
    end)
  )"});
  PluginHost host({root.path()});
  host.tick();
  REQUIRE(host.plugins()[0]->error().has_value());
  CHECK(testsupport::Required::of(host.plugins()[0]->error())
            .message.find("got nil no device") != std::string::npos);
}

TEST_CASE("PluginHost: an answer that no plugin waits for is dropped") {
  const TempFolder root;
  writePlugin(root, {.folder = "a", .name = "a"});
  RecordingDevice device;  // outlives the host
  PluginHost host({root.path()});
  connect(host, device);
  device.answers.push_back({77U, EXEC_STATUS_OK, "lost"});
  host.tick();
  CHECK(device.answers.empty());
  CHECK(device.calls.empty());
}

TEST_CASE("PluginHost: reload ends the tasks of the old plugins") {
  const TempFolder root;
  writePlugin(root, {.folder = "a", .name = "a", .script = R"(
    task.spawn(function() task.sleep(1000) end)
  )"});
  RecordingDevice device;  // outlives the host
  PluginHost host({root.path()});
  connect(host, device);
  host.tick();
  REQUIRE(host.plugins()[0]->taskCount() == 1U);
  host.reload();
  // The new plugin has its own task, which has not run yet.
  CHECK(host.plugins()[0]->taskCount() == 1U);
  CHECK(host.nextWake() == std::chrono::milliseconds(0));
}

TEST_CASE("PluginHost: each plugin has its fingers, which a reload releases") {
  const TempFolder root;
  const std::string script = R"(
    task.spawn(function() scrcpyChannel.touch("down", 0, 0, 2) end)
  )";
  writePlugin(root, {.folder = "a", .name = "a", .script = script});
  writePlugin(root, {.folder = "b", .name = "b", .script = script});
  RecordingDevice device;  // outlives the host
  PluginHost host({root.path()});
  connect(host, device);
  host.tick();
  CHECK(device.calls == Calls{"touch down 0 0 2", "touch down 0 0 12"});
  device.calls.clear();
  host.reload();
  CHECK(device.calls == Calls{"touch up 0 0 2", "touch up 0 0 12"});
}

TEST_CASE("PluginHost: a card starts and stops with its mirror") {
  const TempFolder root;
  writePlugin(root, {.folder = "a", .name = "a", .script = R"(
    plugin.registerMirrorPluginCard{ build = function(card, scrcpyChannel)
      card:add(ui.IconButton{ icon = 'mic', text = 'x' })
      task.spawn(function()
        scrcpyChannel.key("HOME", "down")
        task.sleep(100000)
      end)
    end }
  )"});
  RecordingDevice device;  // outlives the host
  PluginHost host({root.path()});
  connect(host, device);
  const LuaPlugin& plugin = *host.plugins()[0];
  CHECK(plugin.hasCard());
  // Only the first mirror runs: only it has a card. Each card has its own
  // scrcpyChannel.
  host.tick();
  CHECK(plugin.cardTree(MIRROR_SLOT_FIRST) != nullptr);
  CHECK(plugin.cardTree(MIRROR_SLOT_SECOND) == nullptr);
  device.secondReady = true;
  host.tick();
  CHECK(plugin.cardTree(MIRROR_SLOT_SECOND) != nullptr);
  CHECK(plugin.taskCount() == 2U);
  CHECK(device.calls == Calls{"key down 3", "second key down 3"});

  // The second mirror stops: its card's task ends, and the key that it held
  // is forgotten, not sent: the mirror is gone.
  device.calls.clear();
  device.secondReady = false;
  host.tick();
  CHECK(plugin.cardTree(MIRROR_SLOT_SECOND) == nullptr);
  CHECK(plugin.taskCount() == 1U);
  CHECK(device.calls.empty());
  // The first card goes on.
  CHECK(plugin.cardTree(MIRROR_SLOT_FIRST) != nullptr);
}

TEST_CASE("PluginHost: reload starts the cards of the mirrors again") {
  const TempFolder root;
  writePlugin(root, {.folder = "a", .name = "a"});
  RecordingDevice device;  // outlives the host
  PluginHost host({root.path()});
  connect(host, device);
  host.tick();
  REQUIRE(host.plugins()[0]->cardTree(MIRROR_SLOT_FIRST) != nullptr);
  host.reload();
  CHECK(host.plugins()[0]->cardTree(MIRROR_SLOT_FIRST) == nullptr);
  host.tick();
  CHECK(host.plugins()[0]->cardTree(MIRROR_SLOT_FIRST) != nullptr);
}

TEST_CASE("PluginHost: the input goes to the watchers or to the capture") {
  const TempFolder root;
  writePlugin(root, {.folder = "a", .name = "a", .script = R"(
    firstMirrorWindowsOverlay.onInput(function(e) adbDeviceChannel.shell("a " .. e.kind) end)
  )"});
  writePlugin(root, {.folder = "b", .name = "b", .script = R"(
    firstMirrorWindowsOverlay.onInput(function(e) adbDeviceChannel.shell("b " .. e.kind) end)
    task.spawn(function()
      task.sleep(10)
      local cap = firstMirrorWindowsOverlay.capture()
      local e = cap:next()
      adbDeviceChannel.shell("b took " .. e.kind)
    end)
  )"});
  writePlugin(root,
              {.folder = "c", .name = "c", .script = "assert(overlay == nil)"});
  const auto now = std::make_shared<TimePoint>();
  Limits limits;
  limits.clock = [now] { return *now; };
  RecordingDevice device;  // outlives the host
  PluginHost host({root.path()}, limits);
  connect(host, device);
  host.tick();
  CHECK_FALSE(host.pointer(MIRROR_SLOT_FIRST,
                           {POINTER_KIND_PRESS, 1.0F, 1.0F, 0.0F}, 4.0F));
  CHECK(device.calls == Calls{"shell a press", "shell b press"});
  device.calls.clear();
  host.pointer(MIRROR_SLOT_FIRST, {POINTER_KIND_RELEASE, 1.0F, 1.0F, 0.0F},
               4.0F);
  device.calls.clear();
  *now += std::chrono::milliseconds(10);
  host.tick();
  REQUIRE(host.scene(MIRROR_SLOT_FIRST).capture().has_value());
  // The capture takes it: no one watches it.
  CHECK(host.pointer(MIRROR_SLOT_FIRST, {POINTER_KIND_PRESS, 1.0F, 1.0F, 0.0F},
                     4.0F));
  host.tick();
  CHECK(device.calls == Calls{"shell b took press"});
}

TEST_CASE("PluginHost: a hidden overlay has no watch and no capture") {
  const TempFolder root;
  writePlugin(root, {.folder = "a", .name = "a", .script = R"(
    firstMirrorWindowsOverlay.onInput(function(e) adbDeviceChannel.shell("seen") end)
  )"});
  RecordingDevice device;  // outlives the host
  PluginHost host({root.path()});
  connect(host, device);
  host.scene(MIRROR_SLOT_FIRST).setShown(false);
  CHECK_FALSE(host.pointer(MIRROR_SLOT_FIRST,
                           {POINTER_KIND_HOVER, 1.0F, 1.0F, 0.0F}, 4.0F));
  CHECK(device.calls.empty());
}

TEST_CASE("PluginHost: a new display size clears the shapes and is told") {
  const TempFolder root;
  writePlugin(root, {.folder = "a", .name = "a", .script = R"(
    firstMirrorWindowsOverlay.rect(0, 0, 1, 1)
    firstMirrorWindowsOverlay.onResize(function(w, h)
      firstMirrorWindowsOverlay.text(0, 0, w .. "x" .. h)
    end)
  )"});
  RecordingDevice device;  // outlives the host
  PluginHost host({root.path()});
  device.display = {1080U, 2400U};
  connect(host, device);
  REQUIRE(host.scene(MIRROR_SLOT_FIRST).drawing(0U).shapes.size() == 1U);
  host.tick();
  REQUIRE(host.scene(MIRROR_SLOT_FIRST).drawing(0U).shapes.size() == 1U);
  CHECK(host.scene(MIRROR_SLOT_FIRST).drawing(0U).shapes[0].text ==
        "1080x2400");
  // No mirror: the shapes go. The same size again: onResize does not run.
  device.scrcpyReady = false;
  host.tick();
  CHECK(host.scene(MIRROR_SLOT_FIRST).drawing(0U).shapes.empty());
  device.scrcpyReady = true;
  host.tick();
  host.tick();
  CHECK(host.scene(MIRROR_SLOT_FIRST).drawing(0U).shapes.empty());
  device.display = {2400U, 1080U};
  host.tick();
  REQUIRE(host.scene(MIRROR_SLOT_FIRST).drawing(0U).shapes.size() == 1U);
  CHECK(host.scene(MIRROR_SLOT_FIRST).drawing(0U).shapes[0].text ==
        "2400x1080");
}

TEST_CASE("PluginHost: the end of the first mirror ends a capture") {
  const TempFolder root;
  writePlugin(root, {.folder = "a", .name = "a", .script = R"(
    task.spawn(function()
      local cap = firstMirrorWindowsOverlay.capture()
      local e, why = cap:next()
      adbDeviceChannel.shell(why)
    end)
  )"});
  RecordingDevice device;  // outlives the host
  PluginHost host({root.path()});
  connect(host, device);
  host.tick();
  REQUIRE(host.scene(MIRROR_SLOT_FIRST).capture().has_value());
  device.scrcpyReady = false;
  host.tick();
  host.tick();
  CHECK(device.calls == Calls{"shell no device"});
}

TEST_CASE("PluginHost: each mirror has its overlay") {
  const TempFolder root;
  writePlugin(root, {.folder = "a", .name = "a", .script = R"(
    -- A new display clears the shapes: draw after it.
    firstMirrorWindowsOverlay.onResize(function()
      firstMirrorWindowsOverlay.rect(0, 0, 1, 1)
    end)
    firstMirrorWindowsOverlay.onInput(function(e)
      adbDeviceChannel.shell("first " .. e.kind)
    end)
    secondMirrorWindowsOverlay.onInput(function(e)
      adbDeviceChannel.shell("second " .. e.kind)
    end)
    secondMirrorWindowsOverlay.onResize(function(w, h)
      secondMirrorWindowsOverlay.rect(0, 0, 2, 2)
      adbDeviceChannel.shell("second size " .. w .. " " .. h)
    end)
    task.spawn(function()
      task.sleep(10)
      local cap = secondMirrorWindowsOverlay.capture()
      local e, why = cap:next()
      adbDeviceChannel.shell("second took " .. tostring(e and e.kind or why))
    end)
  )"});
  const auto now = std::make_shared<TimePoint>();
  Limits limits;
  limits.clock = [now] { return *now; };
  RecordingDevice device;  // outlives the host
  PluginHost host({root.path()}, limits);
  connect(host, device);
  device.secondReady = true;
  host.tick();
  host.tick();
  CHECK(device.calls == Calls{"shell second size 1000 2000"});
  CHECK(host.scene(MIRROR_SLOT_FIRST).drawing(0U).shapes.size() == 1U);
  CHECK(host.scene(MIRROR_SLOT_SECOND).drawing(0U).shapes.size() == 1U);
  device.calls.clear();
  // The input of a mirror goes to the watchers of its overlay only.
  CHECK_FALSE(host.pointer(MIRROR_SLOT_SECOND,
                           {POINTER_KIND_HOVER, 1.0F, 1.0F, 0.0F}, 4.0F));
  CHECK(device.calls == Calls{"shell second hover"});
  device.calls.clear();
  // A capture of the second overlay takes the input of the second mirror
  // only.
  *now += std::chrono::milliseconds(10);
  host.tick();
  CHECK_FALSE(host.scene(MIRROR_SLOT_FIRST).capture().has_value());
  REQUIRE(host.scene(MIRROR_SLOT_SECOND).capture().has_value());
  CHECK_FALSE(host.pointer(MIRROR_SLOT_FIRST,
                           {POINTER_KIND_PRESS, 1.0F, 1.0F, 0.0F}, 4.0F));
  CHECK(device.calls == Calls{"shell first press"});
  device.calls.clear();
  // The second mirror stops: its shapes go, and its capture ends. The first
  // overlay keeps its shapes.
  device.secondReady = false;
  host.tick();
  host.tick();
  CHECK(device.calls == Calls{"shell second took no device"});
  CHECK(host.scene(MIRROR_SLOT_SECOND).drawing(0U).shapes.empty());
  CHECK(host.scene(MIRROR_SLOT_FIRST).drawing(0U).shapes.size() == 1U);
}

TEST_CASE("PluginHost: a plugin that is off is listed, but not loaded") {
  const TempFolder root;
  writePlugin(root, {.folder = "a", .name = "a"});
  writePlugin(root, {.folder = "b", .name = "b"});
  kvstorage::MemoryKvBackend backend;
  backend.texts["plugins.list"] = "off = ['b']\n";
  auto store = kvstorage::Store::open(backend);
  RecordingDevice device;  // outlives the host
  PluginHost host({root.path()}, {}, nullptr, &store);
  connect(host, device);
  host.tick();
  CHECK(namesOf(host) == std::vector<std::string>{"a", "b"});
  CHECK_FALSE(host.plugins()[0]->isOff());
  CHECK(host.plugins()[1]->isOff());
  CHECK_FALSE(host.plugins()[1]->error().has_value());
  CHECK(host.plugins()[1]->cardTree(MIRROR_SLOT_FIRST) == nullptr);
  CHECK(host.plugins()[1]->folder() == root.path() / "b");
}

TEST_CASE("PluginHost: the switch of one plugin keeps the tasks of others") {
  const TempFolder root;
  writePlugin(root, {.folder = "a", .name = "a", .script = R"(
    task.spawn(function() task.sleep(100000) end)
  )"});
  writePlugin(root, {.folder = "b", .name = "b"});
  kvstorage::MemoryKvBackend backend;
  auto store = kvstorage::Store::open(backend);
  RecordingDevice device;  // outlives the host
  PluginHost host({root.path()}, {}, nullptr, &store);
  connect(host, device);
  host.tick();
  REQUIRE(host.plugins()[0]->taskCount() == 1U);
  const LuaPlugin* const first = host.plugins()[0].get();
  const uint64_t generation = host.generation();

  host.setOff("b", true);
  CHECK(host.generation() == generation + 1U);
  CHECK(host.plugins()[1]->isOff());
  CHECK(host.plugins()[0].get() == first);
  CHECK(host.plugins()[0]->taskCount() == 1U);
  CHECK(PluginListSettings::readOff(&store) == PluginListSettings::Names{"b"});

  // On again: loaded in its place, with its card on the mirror that runs.
  host.setOff("b", false);
  CHECK_FALSE(host.plugins()[1]->isOff());
  CHECK(host.plugins()[1]->cardTree(MIRROR_SLOT_FIRST) != nullptr);
  CHECK(PluginListSettings::readOff(&store).empty());

  // No such plugin, or no change: nothing.
  host.setOff("b", false);
  host.setOff("nobody", true);
  CHECK(host.generation() == generation + 2U);
}

TEST_CASE("PluginHost: reload reads the off list again") {
  const TempFolder root;
  writePlugin(root, {.folder = "a", .name = "a"});
  kvstorage::MemoryKvBackend backend;
  auto store = kvstorage::Store::open(backend);
  PluginHost host({root.path()}, {}, nullptr, &store);
  CHECK_FALSE(host.plugins()[0]->isOff());
  PluginListSettings::writeOff(store, {"a"});
  host.reload();
  CHECK(host.plugins()[0]->isOff());
}

TEST_CASE("PluginHost: the options of the plugins are kept in the store") {
  const TempFolder root;
  writePlugin(root, {.folder = "a", .name = "rec", .script = R"(
    plugin.registerOption{ key = "bitrate", type = "integer", default = 8,
      title = "Bit rate" }
  )"});
  kvstorage::MemoryKvBackend backend;
  auto store = kvstorage::Store::open(backend);
  {
    const PluginHost host({root.path()}, {}, nullptr, &store);
    REQUIRE(host.plugins()[0]->setOption("bitrate", int64_t{20}));
  }
  const PluginHost again({root.path()}, {}, nullptr, &store);
  CHECK(again.plugins()[0]->option("bitrate") ==
        options::OptionValue{int64_t{20}});

  // With no store, the values live in the host, across a reload.
  PluginHost alone({root.path()});
  REQUIRE(alone.plugins()[0]->setOption("bitrate", int64_t{30}));
  alone.reload();
  CHECK(alone.plugins()[0]->option("bitrate") ==
        options::OptionValue{int64_t{30}});
  // And so does the off list.
  alone.setOff("rec", true);
  alone.reload();
  CHECK(alone.plugins()[0]->isOff());
}

TEST_CASE("PluginHost: a pack loads as its folder would") {
  const TempFolder root;
  root.write("packs/rec.ivplugin",
             test::zipOf({{"plugin.toml",
                           "name = \"rec\"\ntitle = \"Recorder\"\n"
                           "entry_point = \"panel.lua\"\n"
                           "files = [\"panel.lua\"]\n"},
                          {"panel.lua", BUTTON_CARD}}));
  writePlugin(root, {.folder = "packs/folder", .name = "folder"});
  const PluginHost host({root.path() / "packs"}, {}, nullptr, nullptr,
                        {.packs = root.path() / "cache"});
  REQUIRE(namesOf(host) == std::vector<std::string>{"folder", "rec"});
  const LuaPlugin& pack = *host.plugins()[1];
  CHECK_FALSE(pack.error().has_value());
  CHECK(pack.manifest().title == "Recorder");
  CHECK(pack.folder().parent_path() == root.path() / "cache");
}

TEST_CASE("PluginHost: a pack that does not unpack is a broken plugin") {
  const TempFolder root;
  root.write("rec.ivplugin", "not a zip");
  root.write("other.ivplugin", test::zipOf({{"panel.lua", BUTTON_CARD}}));
  const PluginHost host({root.path()}, {}, nullptr, nullptr,
                        {.packs = root.path() / "cache"});
  REQUIRE(namesOf(host) == std::vector<std::string>{"other", "rec"});
  CHECK(host.plugins()[0]->error().has_value());
  CHECK(host.plugins()[1]->error().has_value());

  // With no cache, a pack does not load.
  const TempFolder bare;
  bare.write("rec.ivplugin",
             test::zipOf({{"plugin.toml", "name = \"rec\"\n"}}));
  const PluginHost noCache({bare.path()});
  REQUIRE(namesOf(noCache) == std::vector<std::string>{"rec"});
  REQUIRE(noCache.plugins()[0]->error().has_value());
  CHECK(testsupport::Required::of(noCache.plugins()[0]->error()).message ==
        "this window loads no packs");
}

TEST_CASE("PluginHost: painters paint in list order, and a failing one goes") {
  const TempFolder root;
  writePlugin(root, {.folder = "a", .name = "ay", .script = R"(
    plugin.registerLogcatPainter(function(line)
      if line.tag == "boom" then error("boom") end
      return { { color = "red" } }
    end))"});
  writePlugin(root, {.folder = "b", .name = "bee", .script = R"(
    plugin.registerLogcatPainter(function() return { { color = "blue" } } end))"});
  PluginHost host({root.path()});
  host.setLogContext({});
  CHECK(host.paintsLines());
  CHECK_FALSE(host.paintsQuery());

  LogLineView line;
  line.text = "text";
  std::vector<LogPaint> paints;
  host.paintLine(line, LOG_PANEL_LOG, paints);
  REQUIRE(paints.size() == 2U);
  CHECK(paints[0].look.color.hue == ui::USER_HUE_RED);
  CHECK(paints[1].look.color.hue == ui::USER_HUE_BLUE);

  const uint64_t before = host.paintRevision();
  paints.clear();
  line.tag = "boom";
  host.paintLine(line, LOG_PANEL_LOG, paints);
  CHECK(paints.size() == 1U);
  CHECK(host.plugins()[0]->error());
  CHECK(host.paintRevision() > before);

  const uint64_t failed = host.paintRevision();
  host.setOff("bee", true);
  CHECK(host.paintRevision() != failed);
  CHECK_FALSE(host.paintsLines());
}

TEST_CASE(
    "PluginHost: a plugin keeps its storage, and onStart runs each load") {
  const TempFolder root;
  writePlugin(root, {.folder = "a", .name = "ay", .script = R"(
    plugin.onStart(function()
      local runs = (storage.get('runs') or 0) + 1
      print(storage.set('runs', runs))
      print(storage.set('bad key', 1))
    end)
  )"});
  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  PluginHost host({root.path()}, {}, nullptr, &store);
  const kvstorage::SettingKey runs{"plugins.storage.ay", "runs"};
  CHECK_FALSE(store.get(runs));
  host.tick();
  host.tick();
  CHECK(store.get(runs) == kvstorage::Value{int64_t{1}});
  host.reload();
  host.tick();
  CHECK(store.get(runs) == kvstorage::Value{int64_t{2}});
  // A key that the store refuses gives the reason.
  const auto& lines = host.plugins()[0]->log().lines();
  CHECK(lines.back().text.starts_with("nil\tbad name of a key"));
}

TEST_CASE("PluginHost: each plugin gets its own arguments, at each load") {
  const TempFolder root;
  const char* const script = "print(plugin.args.ticket, plugin.args.more)\n";
  writePlugin(root, {.folder = "p/a", .name = "ay", .script = script});
  writePlugin(root, {.folder = "p/b", .name = "bee", .script = script});
  root.write("args/ay/ticket", "T 1\xC3\xA4");
  root.write("args/ay/more", "");
  root.write("args/gone/ticket", "of no plugin");
  PluginHost host({root.path() / "p"}, {}, nullptr, nullptr,
                  {.arguments = root.path() / "args"});
  // What the plugin printed last, before the line of its load.
  const auto printed = [&host](const size_t i_plugin) {
    const auto& lines = host.plugins()[i_plugin]->log().lines();
    REQUIRE(lines.size() >= 2U);
    return lines[lines.size() - 2U].text;
  };
  CHECK(printed(0U) == "T 1\xC3\xA4\t");
  CHECK(printed(1U) == "nil\tnil");
  host.reload();
  CHECK(printed(0U) == "T 1\xC3\xA4\t");
  host.setOff("ay", true);
  host.setOff("ay", false);
  CHECK(printed(0U) == "T 1\xC3\xA4\t");
}

}  // namespace iv::plugin
