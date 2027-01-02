#pragma once

// What the tests of the Lua plugins share: a plugin with a fake clock, an
// overlay and channels that record.

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "PluginTestSupport.h"
#include "iv/plugin/core/OptionStore.h"
#include "iv/plugin/core/OverlayScene.h"
#include "iv/plugin/lua/LuaPlugin.h"
#include "support/Required.h"

namespace iv::plugin::test {

using std::chrono::milliseconds;

// A clock that moves only when the test moves it. With step, it also moves at
// each look, as the time that Lua code takes.
struct FakeClock {
  std::shared_ptr<TimePoint> now = std::make_shared<TimePoint>();
  std::shared_ptr<milliseconds> step = std::make_shared<milliseconds>(0);

  std::function<TimePoint()> function() const {
    return [now = now, step = step] {
      *now += *step;
      return *now;
    };
  }
  void advance(const milliseconds i_time) const { *now += i_time; }
};

// The script of a plugin whose card holds what i_body adds: i_body is the
// body of build(card, scrcpyChannel), after one line. So a line of i_body is
// one more in panel.lua.
inline std::string card(const std::string& i_body) {
  return "plugin.registerMirrorPluginCard{ build = function(card, "
         "scrcpyChannel)\n" +
         i_body + "\nend }\n";
}

struct Loaded {
  TempFolder folder;
  FakeClock clock;
  // The overlays of the two mirrors, before the plugin, which they outlive.
  OverlayScene scene;
  OverlayScene secondScene;
  RecordingDevice device;     // as the scene
  MemoryOptionStore options;  // as the scene
  MemoryOptionStore storage;  // as the scene
  std::unique_ptr<LuaPlugin> plugin;

  // One frame of the host. The first mirror runs or not: its card starts or
  // stops when that changes. The answers of exec go to the plugin, then its
  // tasks run for 4 ms of the clock.
  void tick(const bool i_ready = true) {
    if (i_ready != device.scrcpyReady) {
      device.scrcpyReady = i_ready;
      if (i_ready) {
        plugin->startCard(MIRROR_SLOT_FIRST);
      } else {
        plugin->stopCard(MIRROR_SLOT_FIRST);
      }
    }
    for (const ExecDone& done : device.adb().takeExecDone()) {
      plugin->finishExec(done);
    }
    plugin->tick(*clock.now + milliseconds(4));
  }
  void ticks(const uint32_t i_count) {
    for (uint32_t i = 0U; i < i_count; ++i) {
      tick();
    }
  }
  std::string error() const {
    return plugin->error() ? plugin->error()->message : std::string();
  }
  // The column of the first mirror's card.
  const GridLayout& column() const {
    const Component* const tree = plugin->cardTree(MIRROR_SLOT_FIRST);
    REQUIRE(tree != nullptr);
    return std::get<GridLayout>(tree->node);
  }
};

// Loads panel.lua, with i_script in it, as the host does with the first mirror
// running: if the plugin registered a card, the card starts.
inline std::unique_ptr<Loaded> load(
    const std::string& i_script, Limits i_limits = {},
    const uint32_t i_index = 0U,
    std::map<std::string, std::string> i_arguments = {}) {
  auto loaded = std::make_unique<Loaded>();
  loaded->folder.write("panel.lua", i_script);
  i_limits.clock = loaded->clock.function();
  Manifest manifest;
  manifest.name = "tasks";
  manifest.title = "Tasks";
  manifest.entryPoint = "panel.lua";
  manifest.files = {"panel.lua"};
  loaded->scene.resize(i_index + 1U);
  loaded->secondScene.resize(i_index + 1U);
  loaded->plugin =
      LuaPlugin::load(manifest, loaded->folder.path(), i_limits,
                      {.index = i_index,
                       .scenes = {&loaded->scene, &loaded->secondScene},
                       .channels = &loaded->device.channels(),
                       .options = &loaded->options,
                       .storage = &loaded->storage,
                       .arguments = std::move(i_arguments)});
  if (loaded->plugin->hasCard()) {
    loaded->plugin->startCard(MIRROR_SLOT_FIRST);
  }
  return loaded;
}

inline bool has(const std::string& i_text, const std::string& i_part) {
  return i_text.find(i_part) != std::string::npos;
}

using Calls = std::vector<std::string>;

// Presses the first button of the card, as a part of that card.
inline void press(Loaded& o_loaded) {
  const auto& button =
      std::get<IconButton>(o_loaded.column().cells.at(0U)->node);
  o_loaded.plugin->call(testsupport::Required::of(button.action.pressed),
                        CallArgs{}, MIRROR_SLOT_FIRST);
}

}  // namespace iv::plugin::test
