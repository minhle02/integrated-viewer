#pragma once

#include <cstddef>

struct lua_State;

namespace iv::plugin {

// The global helper: helper.spawnProcess on desktop.
class HelperBindings {
 public:
  // The most helpers of one plugin that run at once.
  static constexpr size_t MOST_OF_PLUGIN = 4U;

  // Sets the global helper. Called in a protected call.
  static void install(lua_State* o_lua);
};

}  // namespace iv::plugin
