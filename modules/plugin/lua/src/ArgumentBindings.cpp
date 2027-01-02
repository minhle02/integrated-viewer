#include "ArgumentBindings.h"

#include "BindingSupport.h"

namespace iv::plugin {
namespace {

int refuseWrite(lua_State* /*o_lua*/) { fail("plugin.args is read-only"); }

// The step of pairs: the next name and value. The values are an upvalue, so
// that the plugin never holds the table that it could change.
int nextArgument(lua_State* const o_lua) {
  lua_settop(o_lua, 2);
  if (lua_next(o_lua, lua_upvalueindex(1)) == 0) {
    lua_pushnil(o_lua);
    return 1;
  }
  return 2;
}

int pairsOfArguments(lua_State* const o_lua) {
  lua_pushvalue(o_lua, lua_upvalueindex(1));
  lua_pushcclosure(o_lua, nextArgument, 1);
  return 1;
}

}  // namespace

void ArgumentBindings::install(lua_State* const o_lua, const int32_t i_plugin) {
  const int32_t plugin = lua_absindex(o_lua, i_plugin);
  lua_newtable(o_lua);  // args, always empty: a write reaches __newindex
  lua_newtable(o_lua);  // its metatable
  lua_newtable(o_lua);  // the values
  for (const auto& [name, value] : Sandbox::contextOf(o_lua).arguments) {
    pushText(o_lua, name);
    pushText(o_lua, value);
    lua_rawset(o_lua, -3);
  }
  lua_pushvalue(o_lua, -1);
  lua_pushcclosure(o_lua, pairsOfArguments, 1);
  lua_setfield(o_lua, -3, "__pairs");
  lua_setfield(o_lua, -2, "__index");
  lua_pushcfunction(o_lua, guarded<refuseWrite>);
  lua_setfield(o_lua, -2, "__newindex");
  lua_pushboolean(o_lua, 0);
  lua_setfield(o_lua, -2, "__metatable");
  lua_setmetatable(o_lua, -2);
  lua_setfield(o_lua, plugin, "args");
}

}  // namespace iv::plugin
