#include "ConfigBindings.h"

#include <cstddef>
#include <expected>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>

#include "BindingSupport.h"
#include "iv/options/OptionSpec.h"

namespace iv::plugin {
namespace {

constexpr const char* PICK_TYPE = "iv.plugin.FilePick";

ConfigAccess* configOf(lua_State* const o_lua) {
  const PluginChannels* const channels = Sandbox::contextOf(o_lua).channels;
  return channels != nullptr ? channels->config : nullptr;
}

FilePicker* pickerOf(lua_State* const o_lua) {
  const PluginChannels* const channels = Sandbox::contextOf(o_lua).channels;
  return channels != nullptr ? channels->files : nullptr;
}

// Refuses a call that is not in a task.
void onlyInTask(lua_State* const o_lua, const char* const i_what) {
  const TaskScheduler* const scheduler = Sandbox::contextOf(o_lua).scheduler;
  if (scheduler == nullptr || scheduler->running(o_lua) == nullptr) {
    fail(std::format("{} works only in a task", i_what));
  }
}

int pushRefusal(lua_State* const o_lua, const char* const i_reason) {
  lua_pushnil(o_lua);
  lua_pushstring(o_lua, i_reason);
  return 2;
}

void pushText(lua_State* const o_lua, const std::string_view i_text) {
  lua_pushlstring(o_lua, i_text.data(), i_text.size());
}

// ---- plugin.onStart

// plugin.onStart(function() end)
int pluginOnStart(lua_State* const o_lua) {
  PluginContext& context = Sandbox::contextOf(o_lua);
  if (context.canvas != nullptr) {
    fail("plugin.onStart does not work in a draw function");
  }
  if (lua_type(o_lua, 1) != LUA_TFUNCTION) {
    fail("plugin.onStart needs a function");
  }
  if (context.hasStart) {
    fail("plugin.onStart was called already");
  }
  lua_settop(o_lua, 1);
  context.startRef = luaL_ref(o_lua, LUA_REGISTRYINDEX);
  context.hasStart = true;
  return 0;
}

// ---- dialog.pickFile

using Pick = std::shared_ptr<PickJob>;

int collectPick(lua_State* const o_lua) {
  if (auto* const pick = static_cast<Pick*>(lua_touserdata(o_lua, 1))) {
    pick->~Pick();
  }
  return 0;
}

// The pick is in a userdata at the top of the stack.
int pickStep(lua_State* const o_lua) {
  {
    const Pick& pick = *static_cast<const Pick*>(
        luaL_checkudata(o_lua, lua_gettop(o_lua), PICK_TYPE));
    if (pick->done) {
      if (!pick->error.empty()) {
        lua_pushnil(o_lua);
        pushText(o_lua, pick->error);
        return 2;
      }
      pushText(o_lua, pick->content);
      pushText(o_lua, pick->name);
      return 2;
    }
    runningTask(o_lua, "dialog.pickFile").wait = PickWait{pick};
  }
  return lua_yieldk(o_lua, 0, 0, again<pickStep>);
}

// dialog.pickFile(): the content and the name, or nil and the reason.
int dialogPickFile(lua_State* const o_lua) {
  {
    runningTask(o_lua, "dialog.pickFile");
    FilePicker* const picker = pickerOf(o_lua);
    if (picker == nullptr) {
      return pushRefusal(o_lua, "no file chooser");
    }
    lua_settop(o_lua, 0);
    // The userdata first: an error of memory must not lose a pick.
    void* const memory = lua_newuserdatauv(o_lua, sizeof(Pick), 0);
    Pick* const pick = new (memory) Pick{};
    luaL_setmetatable(o_lua, PICK_TYPE);
    *pick = picker->pick();
  }
  return pickStep(o_lua);
}

// ---- config

// config.get(): the text of all the configuration.
int configGet(lua_State* const o_lua) {
  onlyInTask(o_lua, "config.get");
  ConfigAccess* const access = configOf(o_lua);
  if (access == nullptr) {
    return pushRefusal(o_lua, "no configuration");
  }
  // In the context: an error of memory in the push jumps over this frame.
  std::string& text = Sandbox::contextOf(o_lua).scratchText;
  text = access->text();
  pushText(o_lua, text);
  return 1;
}

int afterApply(lua_State* const o_lua, int /*i_status*/,
               lua_KContext /*i_context*/);

// The options of config.apply: {replaceAll = bool}, or nothing.
bool replaceAllAt(lua_State* const o_lua, const int32_t i_index) {
  if (lua_isnoneornil(o_lua, i_index)) {
    return false;
  }
  if (lua_type(o_lua, i_index) != LUA_TTABLE) {
    fail("config.apply: the options must be a table");
  }
  allowOnly(o_lua, i_index, {"replaceAll"}, "config.apply");
  const int32_t type = pushField(o_lua, i_index, "replaceAll");
  if (type != LUA_TNIL && type != LUA_TBOOLEAN) {
    fail("config.apply: \"replaceAll\" must be a boolean");
  }
  const bool replaceAll = lua_toboolean(o_lua, -1) != 0;
  lua_pop(o_lua, 1);
  return replaceAll;
}

// config.apply(text, options): true and what was not read, or nil and the
// error.
int configApply(lua_State* const o_lua) {
  {
    Task& task = runningTask(o_lua, "config.apply");
    const std::string_view text = stringAt(o_lua, 1, "config.apply: the text");
    const bool replaceAll = replaceAllAt(o_lua, 2);
    ConfigAccess* const access = configOf(o_lua);
    if (access == nullptr) {
      return pushRefusal(o_lua, "no configuration");
    }
    task.applyAnswer.reset();
    task.wait =
        ApplyWait{access->apply({.plugin = Sandbox::contextOf(o_lua).name,
                                 .text = std::string(text),
                                 .replaceAll = replaceAll})};
  }
  return lua_yieldk(o_lua, 0, 0, afterApply);
}

int wakeApply(lua_State* const o_lua) {
  TaskScheduler& scheduler = schedulerOf(o_lua);
  Task* const task = scheduler.running(o_lua);
  return task != nullptr ? scheduler.pushWake(o_lua, *task) : 0;
}

int afterApply(lua_State* const o_lua, const int /*i_status*/,
               const lua_KContext /*i_context*/) {
  return guarded<wakeApply>(o_lua);
}

// config.onChanged(function() end), or nil to stop it
int configOnChanged(lua_State* const o_lua) {
  PluginContext& context = Sandbox::contextOf(o_lua);
  if (context.canvas != nullptr) {
    fail("config.onChanged does not work in a draw function");
  }
  if (!lua_isnoneornil(o_lua, 1) && lua_type(o_lua, 1) != LUA_TFUNCTION) {
    fail("config.onChanged needs a function, or nil");
  }
  luaL_unref(o_lua, LUA_REGISTRYINDEX, context.configRef);
  context.configRef = PluginContext::NO_REF;
  if (lua_type(o_lua, 1) == LUA_TFUNCTION) {
    lua_settop(o_lua, 1);
    context.configRef = luaL_ref(o_lua, LUA_REGISTRYINDEX);
  } else {
    context.configSeen.reset();
  }
  return 0;
}

// ---- storage

// storage.set(key, value): true, or nil and the reason. nil removes the key.
int storageSet(lua_State* const o_lua) {
  onlyInTask(o_lua, "storage.set");
  const std::string_view key = stringAt(o_lua, 1, "storage.set: the key");
  const int type = lua_type(o_lua, 2);
  if (lua_gettop(o_lua) < 2 || (type != LUA_TNIL && type != LUA_TBOOLEAN &&
                                type != LUA_TNUMBER && type != LUA_TSTRING)) {
    fail("storage.set: the value must be a boolean, a number, a string or nil");
  }
  PluginContext& context = Sandbox::contextOf(o_lua);
  if (context.storage == nullptr) {
    return pushRefusal(o_lua, "no storage");
  }
  {
    const options::OptionId id{.part = context.name, .key = std::string(key)};
    if (type == LUA_TNIL) {
      context.storage->remove(id);
    } else {
      options::OptionValue value = false;
      if (type == LUA_TBOOLEAN) {
        value = lua_toboolean(o_lua, 2) != 0;
      } else if (type == LUA_TNUMBER && lua_isinteger(o_lua, 2) != 0) {
        value = static_cast<int64_t>(lua_tointeger(o_lua, 2));
      } else if (type == LUA_TNUMBER) {
        value = static_cast<double>(lua_tonumber(o_lua, 2));
      } else {
        value = std::string(stringAt(o_lua, 2, "storage.set: the value"));
      }
      auto kept = context.storage->write(id, value);
      if (!kept) {
        context.scratchText = std::move(kept.error());
      } else {
        context.scratchText.clear();
      }
      if (!context.scratchText.empty()) {
        lua_pushnil(o_lua);
        pushText(o_lua, context.scratchText);
        return 2;
      }
    }
  }
  lua_pushboolean(o_lua, 1);
  return 1;
}

// storage.get(key): the value, or nil.
int storageGet(lua_State* const o_lua) {
  onlyInTask(o_lua, "storage.get");
  const std::string_view key = stringAt(o_lua, 1, "storage.get: the key");
  const PluginContext& context = Sandbox::contextOf(o_lua);
  if (context.storage == nullptr) {
    lua_pushnil(o_lua);
    return 1;
  }
  const std::optional<options::OptionValue> value =
      context.storage->read({.part = context.name, .key = std::string(key)});
  if (!value) {
    lua_pushnil(o_lua);
    return 1;
  }
  std::visit(
      [o_lua](const auto& i_held) {
        using Held = std::decay_t<decltype(i_held)>;
        if constexpr (std::is_same_v<Held, bool>) {
          lua_pushboolean(o_lua, i_held ? 1 : 0);
        } else if constexpr (std::is_same_v<Held, int64_t>) {
          lua_pushinteger(o_lua, static_cast<lua_Integer>(i_held));
        } else if constexpr (std::is_same_v<Held, double>) {
          lua_pushnumber(o_lua, i_held);
        } else {
          pushText(o_lua, i_held);
        }
      },
      *value);
  return 1;
}

}  // namespace

void ConfigBindings::install(lua_State* const o_lua, const int32_t i_plugin) {
  const int32_t plugin = lua_absindex(o_lua, i_plugin);
  lua_pushcfunction(o_lua, guarded<pluginOnStart>);
  lua_setfield(o_lua, plugin, "onStart");

  luaL_newmetatable(o_lua, PICK_TYPE);
  lua_pushcfunction(o_lua, collectPick);
  lua_setfield(o_lua, -2, "__gc");
  lua_pop(o_lua, 1);

  const luaL_Reg dialogFunctions[] = {entry<dialogPickFile>("pickFile"),
                                      {nullptr, nullptr}};
  lua_newtable(o_lua);
  luaL_setfuncs(o_lua, dialogFunctions, 0);
  lua_setglobal(o_lua, "dialog");

  const luaL_Reg configFunctions[] = {entry<configGet>("get"),
                                      entry<configApply>("apply"),
                                      entry<configOnChanged>("onChanged"),
                                      {nullptr, nullptr}};
  lua_newtable(o_lua);
  luaL_setfuncs(o_lua, configFunctions, 0);
  lua_setglobal(o_lua, "config");

  const luaL_Reg storageFunctions[] = {
      entry<storageSet>("set"), entry<storageGet>("get"), {nullptr, nullptr}};
  lua_newtable(o_lua);
  luaL_setfuncs(o_lua, storageFunctions, 0);
  lua_setglobal(o_lua, "storage");
}

int32_t ConfigBindings::pushApply(lua_State* const o_lua,
                                  const std::optional<ApplyDone>& i_done) {
  if (!i_done) {
    return pushRefusal(o_lua, "failed");
  }
  if (!i_done->error.empty()) {
    lua_pushnil(o_lua);
    pushText(o_lua, i_done->error);
    return 2;
  }
  lua_pushboolean(o_lua, 1);
  lua_createtable(o_lua, static_cast<int>(i_done->skipped.size()), 0);
  for (size_t at = 0U; at < i_done->skipped.size(); ++at) {
    pushText(o_lua, i_done->skipped[at]);
    lua_rawseti(o_lua, -2, static_cast<lua_Integer>(at) + 1);
  }
  return 2;
}

}  // namespace iv::plugin
