#pragma once

#include <cstdint>
#include <memory>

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

  // Pushes the handle of a helper, which a helper call gave. False: there is
  // none, as too many run: nil and "busy" are pushed instead.
  static bool pushHelper(lua_State* o_lua,
                         std::shared_ptr<DeviceStream> i_stream);
  // With the handle at the top: waits until the stream opens, and gives it,
  // or nil and the reason. The last call of a binding.
  static int waitOpened(lua_State* o_lua);
  // Puts the lines of the error output of each helper in the log. Once in
  // each tick.
  static void logHelperErrors(PluginContext& o_context);
};

}  // namespace iv::plugin
