#include "LogSourceBindings.h"

#include <algorithm>
#include <cmath>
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
constexpr const char* SAVE_TYPE = "iv.plugin.LogSaveStatus";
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

// The reference of the function in a field of the table at 1, or NO_REF.
int functionRef(lua_State* const o_lua, const char* const i_name) {
  const int32_t type = pushField(o_lua, 1, i_name);
  if (type == LUA_TNIL) {
    lua_pop(o_lua, 1);
    return PluginContext::NO_REF;
  }
  if (type != LUA_TFUNCTION) {
    fail(std::format("{}: \"{}\" must be a function", WHAT, i_name));
  }
  return luaL_ref(o_lua, LUA_REGISTRYINDEX);
}

void unref(lua_State* const o_lua, const PluginContext::LogSourceRefs& i_refs) {
  luaL_unref(o_lua, LUA_REGISTRYINDEX, i_refs.closed);
  luaL_unref(o_lua, LUA_REGISTRYINDEX, i_refs.save);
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

// logcat.addSource{ title, files, engine, onSave, onClosed }: the source, or
// nil and the reason.
int addSource(lua_State* const o_lua) {
  runningTask(o_lua, WHAT);
  PluginContext& context = Sandbox::contextOf(o_lua);
  if (lua_type(o_lua, 1) != LUA_TTABLE) {
    fail("logcat.addSource needs a table");
  }
  lua_settop(o_lua, 1);
  allowOnly(o_lua, 1, {"title", "files", "engine", "onSave", "onClosed"}, WHAT);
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
  PluginContext::LogSourceRefs refs;
  refs.closed = functionRef(o_lua, "onClosed");
  refs.save = functionRef(o_lua, "onSave");
  spec.canSave = refs.save != PluginContext::NO_REF;
  spec.engine = takeEngine(o_lua);
  const auto added = sources->add(std::move(spec));
  if (!added) {
    unref(o_lua, refs);
    lua_pushnil(o_lua);
    pushText(o_lua, added.error());
    return 2;
  }
  handle->source = *added;
  context.logSources.emplace(*added, refs);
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
  const PluginContext& context = Sandbox::contextOf(o_lua);
  const uint64_t source = std::exchange(handle.source, 0U);
  if (!context.logSources.contains(source)) {
    return 0;  // it is gone already
  }
  LogSourceBindings::forget(o_lua, source);
  if (LogSources* const sources = sourcesOf(context)) {
    sources->remove(source);
  }
  return 0;
}

// ---- saveStatus: what onSave tells of its save

// The number of the save of the saveStatus at i_index.
uint64_t saveAt(lua_State* const o_lua, const int32_t i_index) {
  const auto* const save =
      static_cast<const uint64_t*>(luaL_testudata(o_lua, i_index, SAVE_TYPE));
  if (save == nullptr) {
    fail("call it with a colon, on the saveStatus of onSave");
  }
  return *save;
}

void report(lua_State* const o_lua, const LogSaveReport& i_report) {
  if (LogSources* const sources = sourcesOf(Sandbox::contextOf(o_lua))) {
    sources->report(i_report);
  }
}

// saveStatus:progress(done), from 0 to 1, or nothing
int saveProgress(lua_State* const o_lua) {
  LogSaveReport now{.save = saveAt(o_lua, 1)};
  if (!lua_isnoneornil(o_lua, 2)) {
    if (lua_type(o_lua, 2) != LUA_TNUMBER) {
      fail("saveStatus:progress needs a number from 0 to 1, or nothing");
    }
    const double done = lua_tonumber(o_lua, 2);
    // Not a number, as of 0 / 0, is not known.
    if (!std::isnan(done)) {
      now.done = std::clamp(done, 0.0, 1.0);
    }
  }
  report(o_lua, now);
  return 0;
}

// saveStatus:done(name), or done()
int saveDone(lua_State* const o_lua) {
  LogSaveReport now{.save = saveAt(o_lua, 1), .state = LOG_SAVE_STATE_DONE};
  if (!lua_isnoneornil(o_lua, 2)) {
    now.text = stringAt(o_lua, 2, "saveStatus:done: the name");
  }
  report(o_lua, now);
  return 0;
}

// saveStatus:fail(reason)
int saveFail(lua_State* const o_lua) {
  report(
      o_lua,
      {.save = saveAt(o_lua, 1),
       .state = LOG_SAVE_STATE_FAILED,
       .text = std::string(stringAt(o_lua, 2, "saveStatus:fail: the reason"))});
  return 0;
}

// saveStatus:cancel()
int saveCancel(lua_State* const o_lua) {
  report(o_lua, {.save = saveAt(o_lua, 1), .state = LOG_SAVE_STATE_CANCELLED});
  return 0;
}

// After onSave, with the saveStatus at 1. Only what onSave did not say itself
// counts: the report of a save that ended goes nowhere.
int saved(lua_State* const o_lua, const int i_status,
          const lua_KContext /*i_context*/) {
  LogSaveReport end{.save = saveAt(o_lua, 1), .state = LOG_SAVE_STATE_DONE};
  if (i_status != LUA_OK && i_status != LUA_YIELD) {
    const std::string_view error = lua_type(o_lua, -1) == LUA_TSTRING
                                       ? stringAt(o_lua, -1, "the error")
                                       : "the plugin has an error";
    Sandbox::contextOf(o_lua).log.add(PLUGIN_LOG_LEVEL_ERROR,
                                      std::format("onSave: {}", error));
    end.state = LOG_SAVE_STATE_FAILED;
    end.text = error;
  }
  report(o_lua, end);
  return 0;
}

// The body of the task: its arguments are the saveStatus, onSave and the files.
// An error of onSave ends the save, not the plugin: that would close the log.
int runSave(lua_State* const o_lua) {
  lua_pushvalue(o_lua, 1);
  lua_insert(o_lua, 3);  // the saveStatus, onSave, the saveStatus, the files
  const int status = lua_pcallk(o_lua, 2, 0, 0, 0, saved);
  return saved(o_lua, status, 0);
}

void makeType(lua_State* const o_lua, const char* const i_name,
              const luaL_Reg* const i_methods) {
  luaL_newmetatable(o_lua, i_name);
  lua_newtable(o_lua);
  luaL_setfuncs(o_lua, i_methods, 0);
  lua_setfield(o_lua, -2, "__index");
  lua_pop(o_lua, 1);
}

}  // namespace

void LogSourceBindings::install(lua_State* const o_lua) {
  const luaL_Reg methods[] = {entry<sourceOpen>("open"),
                              entry<sourceRemove>("remove"),
                              {nullptr, nullptr}};
  makeType(o_lua, SOURCE_TYPE, methods);
  const luaL_Reg saveMethods[] = {entry<saveProgress>("progress"),
                                  entry<saveDone>("done"),
                                  entry<saveFail>("fail"),
                                  entry<saveCancel>("cancel"),
                                  {nullptr, nullptr}};
  makeType(o_lua, SAVE_TYPE, saveMethods);

  lua_getglobal(o_lua, "logcat");
  lua_pushcfunction(o_lua, guarded<addSource>);
  lua_setfield(o_lua, -2, "addSource");
  lua_pop(o_lua, 1);
}

void LogSourceBindings::pushClosed(lua_State* const o_lua,
                                   const LogSourceClosed& i_closed) {
  const PluginContext& context = Sandbox::contextOf(o_lua);
  lua_rawgeti(o_lua, LUA_REGISTRYINDEX,
              context.logSources.at(i_closed.source).closed);
  lua_pushstring(o_lua, i_closed.end == LOG_SOURCE_END_LOST      ? "lost"
                        : i_closed.end == LOG_SOURCE_END_REMOVED ? "removed"
                                                                 : "replaced");
}

int32_t LogSourceBindings::pushSave(lua_State* const o_lua,
                                    const LogSaveStart& i_start) {
  const PluginContext& context = Sandbox::contextOf(o_lua);
  lua_pushcfunction(o_lua, runSave);
  auto* const save =
      static_cast<uint64_t*>(lua_newuserdatauv(o_lua, sizeof(uint64_t), 0));
  *save = i_start.save;
  luaL_setmetatable(o_lua, SAVE_TYPE);
  lua_rawgeti(o_lua, LUA_REGISTRYINDEX,
              context.logSources.at(i_start.source).save);
  lua_newtable(o_lua);
  lua_Integer at = 0;
  for (const std::string& file : i_start.files) {
    pushText(o_lua, file);
    lua_rawseti(o_lua, -2, ++at);
  }
  return 3;
}

void LogSourceBindings::forget(lua_State* const o_lua,
                               const uint64_t i_source) {
  auto& sources = Sandbox::contextOf(o_lua).logSources;
  const auto found = sources.find(i_source);
  if (found != sources.end()) {
    unref(o_lua, found->second);
    sources.erase(found);
  }
}

void LogSourceBindings::removeAll(PluginContext& o_context) {
  LogSources* const sources = sourcesOf(o_context);
  for (const auto& [source, refs] : std::exchange(o_context.logSources, {})) {
    if (sources != nullptr) {
      sources->remove(source);
    }
  }
}

}  // namespace iv::plugin
