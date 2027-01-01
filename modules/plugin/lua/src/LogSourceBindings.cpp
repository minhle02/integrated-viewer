#include "LogSourceBindings.h"

#include <cstdint>
#include <format>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "BindingSupport.h"
#include "StreamBindings.h"

namespace iv::plugin {
namespace {

constexpr const char* SOURCE_TYPE = "iv.plugin.LogSource";
constexpr const char* WHAT = "logcat.addSource";

// What Lua holds of a source: its number. 0: the plugin removed it.
struct SourceHandle {
  uint64_t source = 0U;
};

LogSources* sourcesOf(const PluginContext& i_context) {
  return i_context.channels != nullptr ? i_context.channels->sources : nullptr;
}

SourceHandle& handleAt(lua_State* const o_lua) {
  auto* const handle =
      static_cast<SourceHandle*>(luaL_testudata(o_lua, 1, SOURCE_TYPE));
  if (handle == nullptr) {
    fail("call it with a colon, on what logcat.addSource gave");
  }
  return *handle;
}

// The list of names in the field files of the table at 1.
std::vector<std::string> filesOf(lua_State* const o_lua) {
  if (pushField(o_lua, 1, "files") != LUA_TTABLE) {
    fail("logcat.addSource: \"files\" must be a list");
  }
  const int32_t list = lua_gettop(o_lua);
  const lua_Unsigned count = lua_rawlen(o_lua, list);
  if (count == 0U) {
    fail("logcat.addSource: the list of files is empty");
  }
  std::vector<std::string> files;
  for (lua_Unsigned at = 1U; at <= count; ++at) {
    lua_rawgeti(o_lua, list, static_cast<lua_Integer>(at));
    files.emplace_back(stringAt(o_lua, -1, "logcat.addSource: a file"));
    lua_pop(o_lua, 1);
  }
  lua_pop(o_lua, 1);
  return files;
}

// Pushes the field onClosed of the table at 1. False: it is not there, and
// nothing is pushed.
bool pushListener(lua_State* const o_lua) {
  const int32_t type = pushField(o_lua, 1, "onClosed");
  if (type == LUA_TNIL) {
    lua_pop(o_lua, 1);
    return false;
  }
  if (type != LUA_TFUNCTION) {
    fail("logcat.addSource: \"onClosed\" must be a function");
  }
  return true;
}

// Takes the helper of the field engine of the table at 1. Its error lines go to
// the source from now on. Null: the field is not there.
std::shared_ptr<DeviceStream> takeEngine(lua_State* const o_lua) {
  if (pushField(o_lua, 1, "engine") == LUA_TNIL) {
    lua_pop(o_lua, 1);
    return nullptr;
  }
  std::shared_ptr<DeviceStream> engine =
      StreamBindings::takeHelper(o_lua, lua_gettop(o_lua));
  lua_pop(o_lua, 1);
  if (!engine) {
    fail("logcat.addSource: \"engine\" must be a helper, which no other has");
  }
  std::erase_if(Sandbox::contextOf(o_lua).helperStreams,
                [&engine](const std::weak_ptr<DeviceStream>& i_helper) {
                  return i_helper.lock() == engine;
                });
  return engine;
}

// logcat.addSource{ title, files, engine, onClosed }: the source, or nil and
// the reason.
int addSource(lua_State* const o_lua) {
  runningTask(o_lua, WHAT);
  PluginContext& context = Sandbox::contextOf(o_lua);
  if (lua_type(o_lua, 1) != LUA_TTABLE) {
    fail("logcat.addSource needs a table");
  }
  lua_settop(o_lua, 1);
  allowOnly(o_lua, 1, {"title", "files", "engine", "onClosed"}, WHAT);
  LogSourceSpec spec;
  spec.plugin = context.name;
  spec.title = stringField(o_lua, 1, "title", WHAT).value_or("");
  if (spec.title.empty()) {
    fail("logcat.addSource: \"title\" is needed");
  }
  spec.files = filesOf(o_lua);
  LogSources* const sources = sourcesOf(context);
  if (sources == nullptr) {
    return pushRefusal(o_lua, "no log");
  }
  spec.log = [&context](const std::string_view i_line) {
    context.log.add(PLUGIN_LOG_LEVEL_WARNING,
                    std::format("helper: {}", i_line));
  };

  // All that takes memory of Lua, before the source is there: an error must not
  // leave a source that nobody knows.
  auto* const handle =
      new (lua_newuserdatauv(o_lua, sizeof(SourceHandle), 0)) SourceHandle{};
  luaL_setmetatable(o_lua, SOURCE_TYPE);
  const int listener = pushListener(o_lua) ? luaL_ref(o_lua, LUA_REGISTRYINDEX)
                                           : PluginContext::NO_REF;
  spec.engine = takeEngine(o_lua);
  const auto added = sources->add(std::move(spec));
  if (!added) {
    luaL_unref(o_lua, LUA_REGISTRYINDEX, listener);
    lua_pushnil(o_lua);
    pushText(o_lua, added.error());
    return 2;
  }
  handle->source = *added;
  context.logSources.emplace(*added, listener);
  return 1;
}

// source:open(): true, or nil and the reason.
int sourceOpen(lua_State* const o_lua) {
  runningTask(o_lua, "source:open");
  const SourceHandle& handle = handleAt(o_lua);
  LogSources* const sources = sourcesOf(Sandbox::contextOf(o_lua));
  if (handle.source == 0U || sources == nullptr) {
    return pushRefusal(o_lua, "removed");
  }
  if (const auto opened = sources->open(handle.source); !opened) {
    lua_pushnil(o_lua);
    pushText(o_lua, opened.error());
    return 2;
  }
  lua_pushboolean(o_lua, 1);
  return 1;
}

// source:remove()
int sourceRemove(lua_State* const o_lua) {
  runningTask(o_lua, "source:remove");
  SourceHandle& handle = handleAt(o_lua);
  PluginContext& context = Sandbox::contextOf(o_lua);
  const uint64_t source = std::exchange(handle.source, 0U);
  const auto found = context.logSources.find(source);
  if (found == context.logSources.end()) {
    return 0;  // it is gone already
  }
  luaL_unref(o_lua, LUA_REGISTRYINDEX, found->second);
  context.logSources.erase(found);
  if (LogSources* const sources = sourcesOf(context)) {
    sources->remove(source);
  }
  return 0;
}

}  // namespace

void LogSourceBindings::install(lua_State* const o_lua) {
  luaL_newmetatable(o_lua, SOURCE_TYPE);
  const luaL_Reg methods[] = {entry<sourceOpen>("open"),
                              entry<sourceRemove>("remove"),
                              {nullptr, nullptr}};
  lua_newtable(o_lua);
  luaL_setfuncs(o_lua, methods, 0);
  lua_setfield(o_lua, -2, "__index");
  lua_pop(o_lua, 1);

  lua_getglobal(o_lua, "logcat");
  lua_pushcfunction(o_lua, guarded<addSource>);
  lua_setfield(o_lua, -2, "addSource");
  lua_pop(o_lua, 1);
}

void LogSourceBindings::pushClosed(lua_State* const o_lua,
                                   const LogSourceClosed& i_closed) {
  PluginContext& context = Sandbox::contextOf(o_lua);
  const auto found = context.logSources.find(i_closed.source);
  lua_rawgeti(o_lua, LUA_REGISTRYINDEX, found->second);
  const bool isLost = i_closed.end == LOG_SOURCE_END_LOST;
  lua_pushstring(o_lua, isLost ? "lost" : "replaced");
  if (isLost) {
    luaL_unref(o_lua, LUA_REGISTRYINDEX, found->second);
    context.logSources.erase(found);
  }
}

void LogSourceBindings::removeAll(PluginContext& o_context) {
  LogSources* const sources = sourcesOf(o_context);
  for (const auto& [source, listener] :
       std::exchange(o_context.logSources, {})) {
    if (sources != nullptr) {
      sources->remove(source);
    }
  }
}

}  // namespace iv::plugin
