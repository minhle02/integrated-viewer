#pragma once

// Private to the module: what the files of the bindings share.

#include <algorithm>
#include <format>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

#include "LuaApi.h"
#include "PluginContext.h"
#include "Sandbox.h"
#include "ScriptError.h"
#include "TaskScheduler.h"

namespace iv::plugin {

// A mistake of the script: a Lua error, raised by guarded.
[[noreturn]] inline void fail(std::string i_message) {
  throw ScriptError{std::move(i_message)};
}

template <int (*Binding)(lua_State*)>
constexpr luaL_Reg entry(const char* const i_name) {
  return luaL_Reg{i_name, guarded<Binding>};
}

// The device channel of the window, or null.
inline AdbDeviceChannel* adbOf(lua_State* const o_lua) {
  const PluginChannels* const channels = Sandbox::contextOf(o_lua).channels;
  return channels != nullptr ? channels->adb : nullptr;
}

// The channel of a mirror, or null.
inline ScrcpyChannel* scrcpyOf(lua_State* const o_lua,
                               const MirrorSlot i_slot) {
  const PluginChannels* const channels = Sandbox::contextOf(o_lua).channels;
  return channels != nullptr ? channels->scrcpy.at(i_slot) : nullptr;
}

inline std::string_view stringAt(lua_State* const o_lua, const int32_t i_index,
                                 const char* const i_what) {
  if (lua_type(o_lua, i_index) != LUA_TSTRING) {
    fail(std::format("{} must be a string", i_what));
  }
  size_t size = 0U;
  const char* const text = lua_tolstring(o_lua, i_index, &size);
  return {text, size};
}

inline void pushText(lua_State* const o_lua, const std::string_view i_text) {
  lua_pushlstring(o_lua, i_text.data(), i_text.size());
}

// nil and the reason. Gives the count of values.
inline int pushRefusal(lua_State* const o_lua, const char* const i_reason) {
  lua_pushnil(o_lua);
  lua_pushstring(o_lua, i_reason);
  return 2;
}

inline TaskScheduler& schedulerOf(lua_State* const o_lua) {
  return *Sandbox::contextOf(o_lua).scheduler;
}

// The field of the table at i_table, pushed. Raw, so that no metatable runs.
inline int32_t pushField(lua_State* const o_lua, const int32_t i_table,
                         const char* const i_name) {
  lua_pushstring(o_lua, i_name);
  return lua_rawget(o_lua, i_table);
}

// Refuses a field of the table that is not in the list.
inline void allowOnly(lua_State* const o_lua, const int32_t i_table,
                      const std::initializer_list<std::string_view> i_names,
                      const char* const i_what) {
  lua_pushnil(o_lua);
  while (lua_next(o_lua, i_table) != 0) {
    lua_pop(o_lua, 1);
    if (lua_type(o_lua, -1) != LUA_TSTRING) {
      lua_pop(o_lua, 1);
      fail(std::format("{}: the names of fields are strings", i_what));
    }
    size_t size = 0U;
    const char* const key = lua_tolstring(o_lua, -1, &size);
    const std::string name(key, size);
    if (std::ranges::find(i_names, name) == i_names.end()) {
      lua_pop(o_lua, 1);
      fail(std::format("{}: unknown field \"{}\"", i_what, name));
    }
  }
}

// A string field, or none if it is not there.
inline std::optional<std::string> stringField(lua_State* const o_lua,
                                              const int32_t i_table,
                                              const char* const i_name,
                                              const char* const i_what) {
  const int32_t type = pushField(o_lua, i_table, i_name);
  if (type == LUA_TNIL) {
    lua_pop(o_lua, 1);
    return std::nullopt;
  }
  if (type != LUA_TSTRING) {
    lua_pop(o_lua, 1);
    fail(std::format("{}: \"{}\" must be a string", i_what, i_name));
  }
  size_t size = 0U;
  const char* const text = lua_tolstring(o_lua, -1, &size);
  std::string value(text, size);
  lua_pop(o_lua, 1);
  return value;
}

// The task that runs this call. A call that waits needs one.
inline Task& runningTask(lua_State* const o_lua, const char* const i_what) {
  const TaskScheduler* const scheduler = Sandbox::contextOf(o_lua).scheduler;
  Task* const task = scheduler != nullptr ? scheduler->running(o_lua) : nullptr;
  if (task == nullptr) {
    fail(std::format("{} can wait only in a task", i_what));
  }
  return *task;
}

// The continuation of a call that waits: the call runs again, from the start,
// with the same stack. So nothing that the call holds in C++ may be alive at
// its yield: what it keeps across the wait is in a userdata on the stack.
template <int (*Step)(lua_State*)>
int again(lua_State* const o_lua, const int /*i_status*/,
          const lua_KContext /*i_context*/) {
  // The wait is over: the task has none until the step sets another.
  if (Task* const task = schedulerOf(o_lua).running(o_lua)) {
    task->wait = std::monostate{};
  }
  return guarded<Step>(o_lua);
}

}  // namespace iv::plugin
