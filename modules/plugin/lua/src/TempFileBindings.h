#pragma once

struct lua_State;

namespace iv::plugin {

// The temporary files of a plugin: the global tempFiles.
class TempFileBindings {
 public:
  // Called in a protected call.
  static void install(lua_State* o_lua);
};

}  // namespace iv::plugin
