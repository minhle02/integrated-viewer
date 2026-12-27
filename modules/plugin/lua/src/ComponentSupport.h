#pragma once

// Private to the module: the components as a script holds them, and the
// reading of a table of fields. Bindings.cpp and ComponentBindings.cpp share
// them.

#include <algorithm>
#include <cmath>
#include <format>
#include <initializer_list>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>

#include "BindingSupport.h"
#include "iv/plugin/core/Component.h"

namespace iv::plugin {

constexpr const char* BOX_TYPE = "iv.plugin.Component";

// A component that a script holds. The component is shared with the tree.
struct Box {
  std::shared_ptr<Component> component;
};

// A table argument, read by name. Every access is raw, so a table with a
// metatable cannot run a script in the middle of a binding.
class Fields {
 public:
  Fields(lua_State* const o_lua, const int32_t i_index, std::string i_what)
      : m_lua(o_lua),
        m_table(lua_absindex(o_lua, i_index)),
        m_what(std::move(i_what)) {
    if (lua_type(o_lua, m_table) != LUA_TTABLE) {
      fail(std::format("{} needs a table", m_what));
    }
  }

  // Refuses a field that is not in the lists: a mistake in a name is found at
  // once. i_array: the array part holds children, and its keys are allowed.
  void allow(const std::initializer_list<std::string_view> i_names,
             const std::initializer_list<std::string_view> i_more = {},
             const bool i_array = false) const {
    lua_pushnil(m_lua);
    while (lua_next(m_lua, m_table) != 0) {
      if (i_array && lua_isinteger(m_lua, -2) != 0) {
        lua_pop(m_lua, 1);
        continue;
      }
      if (lua_type(m_lua, -2) != LUA_TSTRING) {
        lua_pop(m_lua, 2);
        fail(std::format("{}: the names of fields are strings", m_what));
      }
      size_t size = 0U;
      const char* const key = lua_tolstring(m_lua, -2, &size);
      const std::string_view name(key, size);
      lua_pop(m_lua, 1);
      if (std::ranges::find(i_names, name) == i_names.end() &&
          std::ranges::find(i_more, name) == i_more.end()) {
        const std::string text(name);
        lua_pop(m_lua, 1);
        fail(std::format("{}: unknown field \"{}\"", m_what, text));
      }
    }
  }

  // Pushes the field and gives its type: LUA_TNIL if it is not there.
  int32_t push(const char* const i_name) const {
    lua_pushstring(m_lua, i_name);
    return lua_rawget(m_lua, m_table);
  }

  bool has(const char* const i_name) const {
    const bool found = push(i_name) != LUA_TNIL;
    lua_pop(m_lua, 1);
    return found;
  }

  std::optional<std::string_view> string(const char* const i_name) const {
    const int32_t type = push(i_name);
    if (type == LUA_TNIL) {
      lua_pop(m_lua, 1);
      return std::nullopt;
    }
    if (type != LUA_TSTRING) {
      lua_pop(m_lua, 1);
      fail(std::format("{}: \"{}\" must be a string", m_what, i_name));
    }
    size_t size = 0U;
    const char* const text = lua_tolstring(m_lua, -1, &size);
    lua_pop(m_lua, 1);  // the table keeps the string
    return std::string_view(text, size);
  }

  std::optional<double> number(const char* const i_name) const {
    const int32_t type = push(i_name);
    if (type == LUA_TNIL) {
      lua_pop(m_lua, 1);
      return std::nullopt;
    }
    if (type != LUA_TNUMBER) {
      lua_pop(m_lua, 1);
      fail(std::format("{}: \"{}\" must be a number", m_what, i_name));
    }
    const double value = lua_tonumber(m_lua, -1);
    lua_pop(m_lua, 1);
    return value;
  }

  std::optional<bool> boolean(const char* const i_name) const {
    const int32_t type = push(i_name);
    if (type == LUA_TNIL) {
      lua_pop(m_lua, 1);
      return std::nullopt;
    }
    if (type != LUA_TBOOLEAN) {
      lua_pop(m_lua, 1);
      fail(std::format("{}: \"{}\" must be true or false", m_what, i_name));
    }
    const bool value = lua_toboolean(m_lua, -1) != 0;
    lua_pop(m_lua, 1);
    return value;
  }

  std::optional<int64_t> integer(const char* const i_name) const {
    const std::optional<double> value = number(i_name);
    if (!value) {
      return std::nullopt;
    }
    if (std::floor(*value) != *value || std::abs(*value) > 1e9) {
      fail(std::format("{}: \"{}\" must be a whole number", m_what, i_name));
    }
    return static_cast<int64_t>(*value);
  }

  const std::string& what() const { return m_what; }
  int32_t index() const { return m_table; }
  lua_State* lua() const { return m_lua; }

 private:
  lua_State* m_lua;
  int32_t m_table;
  std::string m_what;
};

// The function at the index, kept in the registry.
inline FunctionRef refOf(lua_State* const o_lua, const int32_t i_index) {
  lua_pushvalue(o_lua, i_index);
  return FunctionRef{luaL_ref(o_lua, LUA_REGISTRYINDEX)};
}

// A function that a script gave for a field.
inline FunctionRef functionAt(lua_State* const o_lua, const int32_t i_index,
                              const std::string& i_what) {
  if (lua_type(o_lua, i_index) != LUA_TFUNCTION) {
    fail(std::format("{} must be a function", i_what));
  }
  return refOf(o_lua, i_index);
}

// The function of a field, if the field is there.
inline std::optional<FunctionRef> optionalFunction(const Fields& i_fields,
                                                   const char* const i_name) {
  if (i_fields.push(i_name) == LUA_TNIL) {
    lua_pop(i_fields.lua(), 1);
    return std::nullopt;
  }
  const FunctionRef function = functionAt(
      i_fields.lua(), -1, std::format("{}: {}", i_fields.what(), i_name));
  lua_pop(i_fields.lua(), 1);
  return function;
}

// Pushes the userdata of a component. A component has one userdata while a
// script holds it: the weak table of the context finds it, so that two calls
// that give the same component give the same value.
inline void pushBox(lua_State* const o_lua,
                    std::shared_ptr<Component> i_component) {
  const PluginContext& context = Sandbox::contextOf(o_lua);
  lua_rawgeti(o_lua, LUA_REGISTRYINDEX, context.boxesRef);
  if (lua_rawgetp(o_lua, -1, i_component.get()) != LUA_TNIL) {
    lua_remove(o_lua, -2);
    return;
  }
  lua_pop(o_lua, 1);
  void* const memory = lua_newuserdatauv(o_lua, sizeof(Box), 0);
  auto* const box = new (memory) Box{};
  luaL_setmetatable(o_lua, BOX_TYPE);
  const void* const key = i_component.get();
  box->component = std::move(i_component);
  lua_pushvalue(o_lua, -1);
  lua_rawsetp(o_lua, -3, key);
  lua_remove(o_lua, -2);
}

inline Box& boxAt(lua_State* const o_lua, const int32_t i_index,
                  const std::string& i_what) {
  auto* const box = static_cast<Box*>(luaL_testudata(o_lua, i_index, BOX_TYPE));
  if (box == nullptr || !box->component) {
    fail(std::format("{} needs a component", i_what));
  }
  return *box;
}

// A card and a grid take the kinds of the panel only, for now.
inline void requireCardKind(const Component& i_component) {
  if (!ComponentKinds::isCard(i_component.kind())) {
    fail(std::format("{} works on a page only, for now",
                     ComponentKinds::nameOf(i_component.kind())));
  }
}

inline int collectBox(lua_State* const o_lua) {
  static_cast<Box*>(lua_touserdata(o_lua, 1))->~Box();
  return 0;
}

}  // namespace iv::plugin
