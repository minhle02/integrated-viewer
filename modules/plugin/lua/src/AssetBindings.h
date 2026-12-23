#pragma once

#include <cstdint>

struct lua_State;

namespace iv::plugin {

// The declared files of API 2: assets.read and dev.push.
class AssetBindings {
 public:
  // The most bytes that assets.read gives.
  static constexpr uint64_t MOST_READ = uint64_t{1} << 20U;

  // Adds push to the dev table at i_dev, and sets the global assets. Called in
  // a protected call.
  static void install(lua_State* o_lua, int32_t i_dev);
};

}  // namespace iv::plugin
