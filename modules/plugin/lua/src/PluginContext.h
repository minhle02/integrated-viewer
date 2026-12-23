#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "iv/plugin/core/Asset.h"
#include "iv/plugin/core/Component.h"
#include "iv/plugin/core/CustomCanvas.h"
#include "iv/plugin/core/PluginDevice.h"

struct lua_State;

namespace iv::plugin {

class OverlayScene;
class TaskScheduler;
struct Task;

// What the bindings of one plugin's state need, kept in the extra space of the
// state. One for each plugin, and it outlives the state.
struct PluginContext {
  std::string id;
  std::filesystem::path folder;
  // The plugin API that the plugin asked for.
  uint32_t api = 1U;

  // The allocator's count, and its limit.
  uint64_t memoryUsed = 0U;
  uint64_t memoryLimit = 0U;

  // The count hook runs every HOOK_STEP instructions: this many are left.
  int64_t hooksLeft = 0;
  int64_t hooksPerCall = 0;

  // The device and the canvas that a call may use: set around a call only.
  PluginDevice* device = nullptr;
  CustomCanvas* canvas = nullptr;
  // A mirror runs: what dev.ready() gives. Set at each tick.
  bool ready = false;
  // The display that dev.touch of API 2 is in. Set at each tick.
  ScreenInfo display;
  // The plugin's place in the host: its fingers are slot × FINGER_COUNT + 0 to
  // 9 on the device.
  uint32_t slot = 0U;
  // The fingers that are down, with their last point from 0 to 1, and the keys
  // that are down. The app releases them when the plugin stops.
  struct FingerPoint {
    float x = 0.0F;
    float y = 0.0F;
  };
  std::map<uint32_t, FingerPoint> fingersDown;
  std::set<uint32_t> keysDown;

  // The overlay of all plugins, where this one draws in its slot. None: the
  // plugin runs alone, with no overlay.
  OverlayScene* scene = nullptr;
  // Registry references of overlay.onInput and overlay.onResize, or NO_REF.
  static constexpr int NO_REF = -2;  // LUA_NOREF
  int inputRef = NO_REF;
  int resizeRef = NO_REF;

  // The tasks of the plugin, and the clock that they use.
  TaskScheduler* scheduler = nullptr;
  std::function<std::chrono::steady_clock::time_point()> clock;
  // The task that runs now, if any, and what the count hook checks in it.
  Task* currentTask = nullptr;
  std::chrono::steady_clock::time_point sliceStart;
  std::chrono::steady_clock::time_point budgetEnd;
  std::chrono::nanoseconds taskTime{0};
  // The count hook made the task that runs yield, at the end of the budget.
  bool budgetYield = false;

  // The callbacks of dev.exec that wait for their answer: the ticket of the
  // command, and the registry reference of the function.
  static constexpr size_t MOST_EXECS = 16U;
  std::unordered_map<uint64_t, int> execs;

  // The streams that the plugin opened. They close when it stops.
  std::vector<std::weak_ptr<DeviceStream>> streams;
  // A text that a binding pushes, such as the bytes of a stream or a reason of
  // the device. It is not a local of the binding: an error of memory in the
  // push jumps over the binding's frame.
  std::string scratchText;

  // Where the declared files of the plugin come from, and their paths. No
  // source: each one is not found.
  AssetSource* assets = nullptr;
  std::vector<std::string> assetNames;

  // What panel.add was given, while the script loads.
  bool loading = false;
  std::vector<std::shared_ptr<Component>> cards;

  // Registry references of the tables that are given to functions.
  int devRef = -1;
  int uiRef = -1;
};

}  // namespace iv::plugin
