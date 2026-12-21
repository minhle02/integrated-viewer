#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "iv/plugin/core/Component.h"
#include "iv/plugin/core/CustomCanvas.h"
#include "iv/plugin/core/PluginDevice.h"

struct lua_State;

namespace iv::plugin {

// What the bindings of one plugin's state need, kept in the extra space of the
// state. One for each plugin, and it outlives the state.
struct PluginContext {
  std::string id;
  std::filesystem::path folder;

  // The allocator's count, and its limit.
  uint64_t memoryUsed = 0U;
  uint64_t memoryLimit = 0U;

  // The count hook runs every HOOK_STEP instructions: this many are left.
  int64_t hooksLeft = 0;
  int64_t hooksPerCall = 0;

  // The device and the canvas that a call may use: set around a call only.
  PluginDevice* device = nullptr;
  CustomCanvas* canvas = nullptr;

  // The callbacks of dev.exec that wait for their answer: the ticket of the
  // command, and the registry reference of the function.
  static constexpr size_t MOST_EXECS = 16U;
  std::unordered_map<uint64_t, int> execs;

  // What panel.add was given, while the script loads.
  bool loading = false;
  std::vector<std::shared_ptr<Component>> cards;

  // Registry references of the tables that are given to functions.
  int devRef = -1;
  int uiRef = -1;
};

}  // namespace iv::plugin
