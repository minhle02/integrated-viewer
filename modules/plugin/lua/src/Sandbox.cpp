#include "Sandbox.h"

#include <algorithm>
#include <cstdlib>
#include <format>
#include <fstream>
#include <iterator>
#include <string>

#include "BuiltinModules.h"
#include "ScriptError.h"
#include "TaskScheduler.h"
#include "iv/base/Log.h"

namespace iv::plugin {
namespace {

constexpr const char* LOADED_TABLE = "iv.plugin.loaded";
constexpr const char* LOADING_TABLE = "iv.plugin.loading";

// The allocator of the state: it counts bytes, and refuses to go past the
// limit.
void* allocate(void* const i_data, void* const i_pointer,
               const size_t i_oldSize, const size_t i_newSize) {
  auto& context = *static_cast<PluginContext*>(i_data);
  // For a new block, the old size is the type of the object.
  const size_t oldSize = i_pointer == nullptr ? 0U : i_oldSize;
  if (i_newSize == 0U) {
    std::free(i_pointer);
    context.memoryUsed -= oldSize;
    return nullptr;
  }
  if (i_newSize > oldSize &&
      context.memoryUsed + (i_newSize - oldSize) > context.memoryLimit) {
    return nullptr;
  }
  void* const block = std::realloc(i_pointer, i_newSize);
  if (block == nullptr) {
    return nullptr;
  }
  context.memoryUsed = context.memoryUsed + i_newSize - oldSize;
  return block;
}

// An error that no protected call catches: it cannot happen, as every call
// into Lua is protected. A plugin must not end the app.
int panic(lua_State* const o_lua) {
  const char* const message = lua_tostring(o_lua, -1);
  IV_LOG_ERROR("a Lua error that no call caught: {}",
               message != nullptr ? message : "(no message)");
  return 0;
}

void countHook(lua_State* const o_lua, lua_Debug* const /*o_debug*/) {
  PluginContext& context = Sandbox::contextOf(o_lua);
  if (context.scheduler != nullptr &&
      context.scheduler->running(o_lua) != nullptr) {
    // A task: it has no limit of instructions, but of time with no wait, and
    // it yields at the end of the frame's budget.
    const auto now = context.clock();
    const Task& task = *context.currentTask;
    if (task.ownTime + (now - context.sliceStart) > context.taskTime) {
      luaL_error(o_lua, "the task ran %d ms with no wait",
                 static_cast<int>(
                     std::chrono::duration_cast<std::chrono::milliseconds>(
                         context.taskTime)
                         .count()));
    }
    if (now >= context.budgetEnd && lua_isyieldable(o_lua) != 0) {
      context.budgetYield = true;
      lua_yield(o_lua, 0);
    }
    return;
  }
  if (--context.hooksLeft < 0) {
    context.hooksLeft = context.hooksPerCall;
    luaL_error(
        o_lua, "the call ran more than %I instructions",
        static_cast<lua_Integer>(context.hooksPerCall) * Sandbox::HOOK_STEP);
  }
}

// Adds the traceback to the message of an error.
int addTraceback(lua_State* const o_lua) {
  const char* message = lua_tostring(o_lua, 1);
  if (message == nullptr) {
    if (luaL_callmeta(o_lua, 1, "__tostring") != 0 &&
        lua_type(o_lua, -1) == LUA_TSTRING) {
      return 1;
    }
    message = lua_pushfstring(o_lua, "(error object is a %s value)",
                              luaL_typename(o_lua, 1));
  }
  luaL_traceback(o_lua, o_lua, message, 1);
  return 1;
}

// `print` writes one line to the plugin log, not to the app's log.
int printToLog(lua_State* const o_lua) {
  const int32_t count = lua_gettop(o_lua);
  luaL_Buffer buffer;
  luaL_buffinit(o_lua, &buffer);
  for (int32_t index = 1; index <= count; ++index) {
    if (index > 1) {
      luaL_addchar(&buffer, '\t');
    }
    luaL_tolstring(o_lua, index, nullptr);
    luaL_addvalue(&buffer);
  }
  luaL_pushresult(&buffer);
  size_t size = 0U;
  const char* const text = lua_tolstring(o_lua, -1, &size);
  Sandbox::contextOf(o_lua).log.add(PLUGIN_LOG_LEVEL_INFO,
                                    std::string_view(text, size));
  return 0;
}

// The text of a Lua file of the plugin. Throws if there is none.
std::string moduleText(const PluginContext& i_context,
                       const std::string& i_name, const std::string& i_file) {
  std::ifstream stream(i_context.folder / i_file, std::ios::binary);
  if (!stream) {
    throw ScriptError{std::format(
        "module '{}' not found: {} is in files, but not in the plugin", i_name,
        i_file)};
  }
  return std::string(std::istreambuf_iterator<char>(stream),
                     std::istreambuf_iterator<char>());
}

// Puts the module's function on the stack. Everything that holds a string is
// here, and gone when it returns. The dots of the name are folders:
// "gen.schema" is the file gen/schema.lua, which must be in files.
void loadModule(lua_State* const o_lua, const std::string_view i_name) {
  if (i_name.empty() || i_name.find('/') != std::string_view::npos ||
      i_name.find('\\') != std::string_view::npos ||
      i_name.find("..") != std::string_view::npos || i_name.front() == '.' ||
      i_name.back() == '.') {
    throw ScriptError{std::format("bad module name '{}'", i_name)};
  }
  std::string file(i_name);
  std::ranges::replace(file, '.', '/');
  file += ".lua";
  // The app's own modules, such as "flatbuffers", come first.
  if (const auto builtin = BuiltinModules::textOf(file)) {
    if (const auto error = Sandbox::loadText(o_lua, *builtin, file)) {
      throw ScriptError{*error, false};
    }
    return;
  }
  const PluginContext& context = Sandbox::contextOf(o_lua);
  if (std::ranges::find(context.files, file) == context.files.end()) {
    throw ScriptError{std::format(
        "module '{}' not found: {} is not in the files of plugin.toml", i_name,
        file)};
  }
  const std::string text = moduleText(context, std::string(i_name), file);
  if (const auto error = Sandbox::loadText(o_lua, text, file)) {
    throw ScriptError{*error, false};
  }
}

int requireModule(lua_State* const o_lua) {
  if (lua_type(o_lua, 1) != LUA_TSTRING) {
    throw ScriptError{"require needs the name of a module"};
  }
  size_t size = 0U;
  const char* const name = lua_tolstring(o_lua, 1, &size);
  constexpr int32_t LOADED = 2;
  constexpr int32_t LOADING = 3;
  constexpr int32_t RESULT = 4;
  lua_getfield(o_lua, LUA_REGISTRYINDEX, LOADED_TABLE);
  lua_pushvalue(o_lua, 1);
  if (lua_rawget(o_lua, LOADED) != LUA_TNIL) {
    return 1;
  }
  lua_pop(o_lua, 1);
  lua_getfield(o_lua, LUA_REGISTRYINDEX, LOADING_TABLE);
  lua_pushvalue(o_lua, 1);
  if (lua_rawget(o_lua, LOADING) != LUA_TNIL) {
    throw ScriptError{"modules that require each other"};
  }
  lua_pop(o_lua, 1);
  loadModule(o_lua, std::string_view(name, size));
  // From here on nothing in this frame holds a string, so Lua's own errors may
  // jump through it.
  lua_pushvalue(o_lua, 1);
  lua_pushboolean(o_lua, 1);
  lua_rawset(o_lua, LOADING);  // loading[name] = true
  lua_pushvalue(o_lua, 1);
  lua_call(o_lua, 1, 1);
  if (lua_isnil(o_lua, RESULT)) {
    lua_pushboolean(o_lua, 1);
    lua_replace(o_lua, RESULT);
  }
  lua_pushvalue(o_lua, 1);
  lua_pushnil(o_lua);
  lua_rawset(o_lua, LOADING);  // loading[name] = nil
  lua_pushvalue(o_lua, 1);
  lua_pushvalue(o_lua, RESULT);
  lua_rawset(o_lua, LOADED);  // loaded[name] = result
  return 1;
}

// Opens the safe libraries, and takes out what loads files and code.
int openLibraries(lua_State* const o_lua) {
  luaL_requiref(o_lua, LUA_GNAME, luaopen_base, 1);
  luaL_requiref(o_lua, LUA_STRLIBNAME, luaopen_string, 1);
  luaL_requiref(o_lua, LUA_TABLIBNAME, luaopen_table, 1);
  luaL_requiref(o_lua, LUA_MATHLIBNAME, luaopen_math, 1);
  luaL_requiref(o_lua, LUA_UTF8LIBNAME, luaopen_utf8, 1);
  lua_pop(o_lua, 5);
  for (const char* const name : {"dofile", "loadfile", "load"}) {
    lua_pushnil(o_lua);
    lua_setglobal(o_lua, name);
  }
  lua_pushcfunction(o_lua, printToLog);
  lua_setglobal(o_lua, "print");
  lua_pushcfunction(o_lua, guarded<requireModule>);
  lua_setglobal(o_lua, "require");
  lua_newtable(o_lua);
  lua_setfield(o_lua, LUA_REGISTRYINDEX, LOADED_TABLE);
  lua_newtable(o_lua);
  lua_setfield(o_lua, LUA_REGISTRYINDEX, LOADING_TABLE);
  return 0;
}

std::string popError(lua_State* const o_lua) {
  size_t size = 0U;
  const char* const text = lua_tolstring(o_lua, -1, &size);
  std::string message = text != nullptr ? std::string(text, size)
                                        : std::string("(unknown error)");
  lua_pop(o_lua, 1);
  return message;
}

}  // namespace

lua_State* Sandbox::open(PluginContext& o_context) {
  lua_State* const state = lua_newstate(allocate, &o_context);
  if (state == nullptr) {
    return nullptr;
  }
  *static_cast<PluginContext**>(lua_getextraspace(state)) = &o_context;
  lua_atpanic(state, panic);
  lua_pushcfunction(state, openLibraries);
  if (lua_pcall(state, 0, 0, 0) != LUA_OK) {
    lua_close(state);
    return nullptr;
  }
  lua_sethook(state, countHook, LUA_MASKCOUNT, HOOK_STEP);
  return state;
}

void Sandbox::close(lua_State* const o_lua) { lua_close(o_lua); }

PluginContext& Sandbox::contextOf(lua_State* const i_lua) {
  return **static_cast<PluginContext**>(lua_getextraspace(i_lua));
}

std::optional<std::string> Sandbox::loadText(lua_State* const o_lua,
                                             const std::string_view i_text,
                                             const std::string& i_chunkName) {
  const std::string chunk = std::format("@{}", i_chunkName);
  // "t": text only, never a compiled chunk.
  if (luaL_loadbufferx(o_lua, i_text.data(), i_text.size(), chunk.c_str(),
                       "t") != LUA_OK) {
    return popError(o_lua);
  }
  return std::nullopt;
}

std::optional<std::string> Sandbox::call(lua_State* const o_lua,
                                         const int32_t i_args,
                                         const int32_t i_results) {
  PluginContext& context = contextOf(o_lua);
  context.hooksLeft = context.hooksPerCall;
  const int32_t base = lua_gettop(o_lua) - i_args;
  lua_pushcfunction(o_lua, addTraceback);
  lua_insert(o_lua, base);
  const int32_t status = lua_pcall(o_lua, i_args, i_results, base);
  lua_remove(o_lua, base);
  if (status == LUA_OK) {
    return std::nullopt;
  }
  if (status == LUA_ERRMEM) {
    lua_pop(o_lua, 1);
    return std::format("the plugin used more than {} bytes of memory",
                       context.memoryLimit);
  }
  return popError(o_lua);
}

}  // namespace iv::plugin
