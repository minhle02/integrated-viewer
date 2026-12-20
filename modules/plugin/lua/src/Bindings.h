#pragma once

#include <memory>

#include "iv/plugin/core/Component.h"

struct lua_State;

namespace iv::plugin {

// What a script can reach: the globals `ui` and `panel`, and the `dev` table
// that is given to functions.
class Bindings {
 public:
  // Adds the globals, and the registry references of `ui` and `dev` to the
  // context. Called in a protected call.
  static void install(lua_State* o_lua);

  // The card's column: what panel.add was given, in order.
  // Without a state: a column with nothing in it.
  static std::shared_ptr<Component> rootOf(lua_State* i_lua);

  // Pushes the `dev` table, and the `ui` table.
  static void pushDev(lua_State* o_lua);
  static void pushUi(lua_State* o_lua);

  static const char* nameOfDirection(Direction i_direction);
};

}  // namespace iv::plugin
