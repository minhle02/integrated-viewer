#pragma once

#include <cstdint>

#include "iv/plugin/core/LogFields.h"

struct lua_State;

namespace iv::plugin {

// plugin.registerLogcatFieldListener, and the `field` that its functions get.
class LogFieldBindings {
 public:
  // Adds the call to the plugin table at i_plugin.
  static void install(lua_State* o_lua, int32_t i_plugin);

  // Takes the rows away, with their functions.
  static void dropRows(lua_State* o_lua, LogFieldRows& o_rows);

  // Makes the task of onEdit(field), in protected mode. Gives its id, or
  // nothing if too many tasks live.
  static int createEdit(lua_State* o_lua);
  // The same for onPicked(field) of a row. The argument is the FunctionRef, as
  // a light userdata.
  static int createPick(lua_State* o_lua);
};

}  // namespace iv::plugin
