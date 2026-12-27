#pragma once

#include <cstdint>

struct lua_State;

namespace iv::plugin {

// The declared files: assets.read and adbDeviceChannel.push.
class AssetBindings {
 public:
  // The most bytes that assets.read gives.
  static constexpr uint64_t MOST_READ = uint64_t{1} << 20U;

  // Adds push to the adbDeviceChannel table at i_channel, and sets the global
  // assets. Called in a protected call.
  static void install(lua_State* o_lua, int32_t i_channel);
};

}  // namespace iv::plugin
