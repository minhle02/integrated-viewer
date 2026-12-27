#pragma once

#include <cstddef>
#include <cstdint>

struct lua_State;

namespace iv::plugin {

// The remote sources of ADB that a plugin offers: plugin.registerAdbSource,
// and the call of its connect function.
class AdbSourceBindings {
 public:
  // Adds registerAdbSource to the plugin table at i_plugin. Nothing on the
  // web, which runs no processes. Called in a protected call.
  static void install(lua_State* o_lua, int32_t i_plugin);
  // Pushes the function of a task that calls the connect function of the
  // source at i_source in the registry, and gives the helper that it returns
  // to the app. An error of connect goes to the plugin log. Called in a
  // protected call.
  static void pushConnect(lua_State* o_lua, size_t i_source);
};

}  // namespace iv::plugin
