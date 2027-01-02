#pragma once

struct lua_State;

namespace iv::plugin {

// What the plugins reach of the system: the platform, its browser, and its
// dialog of a file to write.
class SystemBindings {
 public:
  // Makes the global system, and adds chooseSaveFile to the global dialog,
  // which is there. Called in a protected call.
  static void install(lua_State* o_lua);
};

}  // namespace iv::plugin
