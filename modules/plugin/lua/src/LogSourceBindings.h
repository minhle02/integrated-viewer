#pragma once

#include <cstdint>

#include "PluginContext.h"

struct lua_State;

namespace iv::plugin {

// logcat.addSource, and what it gives: the logs that a plugin adds.
class LogSourceBindings {
 public:
  // Adds addSource to the global logcat, which is there. Called in a protected
  // call.
  static void install(lua_State* o_lua);

  // Pushes the function of onClosed of the source, and its argument. For a
  // source that ended for good, the function is forgotten.
  static void pushClosed(lua_State* o_lua, const LogSourceClosed& i_closed);

  // Removes each source of the plugin, when it stops. Nothing of Lua runs.
  static void removeAll(PluginContext& o_context);
};

}  // namespace iv::plugin
