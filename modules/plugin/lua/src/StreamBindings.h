#pragma once

#include <cstdint>

#include "PluginContext.h"

struct lua_State;

namespace iv::plugin {

// The streams of API 2: dev.spawn, dev.connect, and what they give.
class StreamBindings {
 public:
  // Adds spawn and connect to the dev table at i_dev, and the types of the
  // handles. Called in a protected call.
  static void install(lua_State* o_lua, int32_t i_dev);
  // Closes each stream that the plugin opened, when it stops.
  static void closeAll(PluginContext& o_context);
};

}  // namespace iv::plugin
