#pragma once

#include <exception>
#include <new>
#include <string>
#include <utility>

#include "LuaApi.h"

namespace iv::plugin {

// A mistake of the script, found by C++ code that a script called. It is thrown
// and caught inside the binding, which then raises it as a Lua error with the
// file and line of the script: Lua's own error jumps over C++ frames, and a
// frame that holds a string would not be cleaned.
class ScriptError : public std::exception {
 public:
  // Lua's own messages have a file and a line already.
  explicit ScriptError(std::string i_message, const bool i_withPosition = true)
      : m_message(std::move(i_message)), m_withPosition(i_withPosition) {}

  const char* what() const noexcept override { return m_message.c_str(); }
  const std::string& message() const { return m_message; }
  bool withPosition() const { return m_withPosition; }

 private:
  std::string m_message;
  bool m_withPosition;
};

// Wraps a binding. It turns a ScriptError of F into a Lua error. Only typed
// catches: in a browser build, a Lua error that jumps through is an exception
// that `catch (...)` would take.
template <int (*Binding)(lua_State*)>
int guarded(lua_State* const o_lua) {
  bool withPosition = true;
  try {
    return Binding(o_lua);
  } catch (const ScriptError& error) {
    withPosition = error.withPosition();
    lua_pushlstring(o_lua, error.message().data(), error.message().size());
  } catch (const std::bad_alloc&) {
    lua_pushliteral(o_lua, "not enough memory");
  }
  if (withPosition) {
    luaL_where(o_lua, 1);
    lua_insert(o_lua, -2);
    lua_concat(o_lua, 2);
  }
  return lua_error(o_lua);
}

}  // namespace iv::plugin
