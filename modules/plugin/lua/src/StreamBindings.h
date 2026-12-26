#pragma once

#include <cstdint>

#include "PluginContext.h"

struct lua_State;

namespace iv::plugin {

// The streams of the device: adbDeviceChannel.spawn and .openTunnel, and what
// they give.
class StreamBindings {
 public:
  // Adds spawn and openTunnel to the adbDeviceChannel table at i_channel, and
  // the types of the handles. Called in a protected call.
  static void install(lua_State* o_lua, int32_t i_channel);
  // Closes each stream that the plugin opened, when it stops.
  static void closeAll(PluginContext& o_context);
};

}  // namespace iv::plugin
