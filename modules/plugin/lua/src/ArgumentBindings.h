#pragma once

#include <cstdint>

struct lua_State;

namespace iv::plugin {

// What the site gave to a plugin: plugin.args, which a plugin only reads.
class ArgumentBindings {
 public:
  // Adds args to the plugin table at i_plugin.
  static void install(lua_State* o_lua, int32_t i_plugin);
};

}  // namespace iv::plugin
