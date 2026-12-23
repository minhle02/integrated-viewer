#pragma once

// What the tests of plugin API 2 share: a plugin with a fake clock, an overlay
// and a device that records.

#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "PluginTestSupport.h"
#include "iv/plugin/core/OverlayScene.h"
#include "iv/plugin/lua/LuaPlugin.h"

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

struct Loaded {
  TempFolder folder;
  FakeClock clock;
  OverlayScene scene;  // before the plugin, which it outlives
  std::unique_ptr<LuaPlugin> plugin;
  RecordingDevice device;

  // The display that dev.touch and the overlay are in.
  ScreenInfo display{1000U, 2000U};

  // One frame of the host: the tasks run for 4 ms of the clock.
  void tick(const bool i_ready = true) {
    plugin->tick(device, *clock.now + milliseconds(4),
                 {.ready = i_ready, .display = display});
  }
  void ticks(const uint32_t i_count) {
    for (uint32_t i = 0U; i < i_count; ++i) {
      tick();
    }
  }
  std::string error() const {
    return plugin->error() ? plugin->error()->message : std::string();
  }
};

inline std::unique_ptr<Loaded> load(const std::string& i_script,
                                    const uint32_t i_api = 2U,
                                    Limits i_limits = {},
                                    const uint32_t i_slot = 0U) {
  auto loaded = std::make_unique<Loaded>();
  loaded->folder.write("panel.lua", i_script);
  i_limits.clock = loaded->clock.function();
  Manifest manifest;
  manifest.id = "tasks";
  manifest.name = "tasks";
  manifest.api = i_api;
  loaded->scene.resize(i_slot + 1U);
  loaded->plugin = LuaPlugin::load(manifest, loaded->folder.path(), i_limits,
                                   {.slot = i_slot, .scene = &loaded->scene});
  return loaded;
}

inline bool has(const std::string& i_text, const std::string& i_part) {
  return i_text.find(i_part) != std::string::npos;
}

using Calls = std::vector<std::string>;

inline void press(Loaded& o_loaded) {
  const auto& column = std::get<GridLayout>(o_loaded.plugin->root().node);
  const auto& button = std::get<IconButton>(column.cells.at(0U)->node);
  o_loaded.plugin->call(std::get<FunctionRef>(button.press), o_loaded.device,
                        {CALL_KIND_PLAIN, 0, DIRECTION_UP, false});
}

}  // namespace iv::plugin::test
