#include "TempFileBindings.h"

#include <cstdint>
#include <memory>
#include <new>
#include <string>
#include <vector>

#include "BindingSupport.h"
#include "iv/plugin/core/TempFiles.h"

namespace iv::plugin {
namespace {

constexpr const char* JOB_TYPE = "iv.plugin.FileJob";

using Job = std::shared_ptr<FileJob>;

TempFiles* tempOf(lua_State* const o_lua) {
  const PluginChannels* const channels = Sandbox::contextOf(o_lua).channels;
  return channels != nullptr ? channels->temp : nullptr;
}

int collectJob(lua_State* const o_lua) {
  if (auto* const job = static_cast<Job*>(lua_touserdata(o_lua, 1))) {
    job->~Job();
  }
  return 0;
}

// Pushes an empty job. Before the call that fills it: an error of memory must
// not lose a job.
Job& newJob(lua_State* const o_lua) {
  void* const memory = lua_newuserdatauv(o_lua, sizeof(Job), 0);
  Job* const job = new (memory) Job{};
  luaL_setmetatable(o_lua, JOB_TYPE);
  return *job;
}

// The job is in a userdata at the top of the stack.
int jobStep(lua_State* const o_lua) {
  {
    const Job& job = *static_cast<const Job*>(
        luaL_checkudata(o_lua, lua_gettop(o_lua), JOB_TYPE));
    if (job->done) {
      if (!job->error.empty()) {
        lua_pushnil(o_lua);
        pushText(o_lua, job->error);
        return 2;
      }
      if (job->text.empty()) {
        lua_pushboolean(o_lua, 1);
      } else {
        pushText(o_lua, job->text);
      }
      return 1;
    }
    runningTask(o_lua, "this call").wait = FileWait{job};
  }
  return lua_yieldk(o_lua, 0, 0, again<jobStep>);
}

// The list of paths at i_index.
std::vector<std::string> pathsAt(lua_State* const o_lua,
                                 const int32_t i_index) {
  if (lua_type(o_lua, i_index) != LUA_TTABLE) {
    fail("tempFiles.saveAs: the paths must be a list");
  }
  const lua_Unsigned count = lua_rawlen(o_lua, i_index);
  if (count == 0U) {
    fail("tempFiles.saveAs: the list of paths is empty");
  }
  std::vector<std::string> paths;
  for (lua_Unsigned at = 1U; at <= count; ++at) {
    lua_rawgeti(o_lua, i_index, static_cast<lua_Integer>(at));
    paths.emplace_back(stringAt(o_lua, -1, "tempFiles.saveAs: a path"));
    lua_pop(o_lua, 1);
  }
  return paths;
}

// tempFiles.create(name): the path, or nil and the reason.
int tempCreate(lua_State* const o_lua) {
  runningTask(o_lua, "tempFiles.create");
  TempFiles* const files = tempOf(o_lua);
  if (files == nullptr) {
    return pushRefusal(o_lua, "no temporary files");
  }
  lua_settop(o_lua, 1);
  Job& job = newJob(o_lua);
  job = files->create(
      {.plugin = Sandbox::contextOf(o_lua).name,
       .name = std::string(stringAt(o_lua, 1, "tempFiles.create: the name"))});
  return jobStep(o_lua);
}

// tempFiles.remove(path): true, or nil and the reason.
int tempRemove(lua_State* const o_lua) {
  runningTask(o_lua, "tempFiles.remove");
  TempFiles* const files = tempOf(o_lua);
  if (files == nullptr) {
    return pushRefusal(o_lua, "no temporary files");
  }
  lua_settop(o_lua, 1);
  Job& job = newJob(o_lua);
  job = files->remove(
      {.plugin = Sandbox::contextOf(o_lua).name,
       .path = std::string(stringAt(o_lua, 1, "tempFiles.remove: the path"))});
  return jobStep(o_lua);
}

// tempFiles.saveAs(paths, name): the name of the file, or nil and the reason.
int tempSaveAs(lua_State* const o_lua) {
  runningTask(o_lua, "tempFiles.saveAs");
  TempFiles* const files = tempOf(o_lua);
  if (files == nullptr) {
    return pushRefusal(o_lua, "no temporary files");
  }
  lua_settop(o_lua, 2);
  Job& job = newJob(o_lua);
  job = files->saveAs(
      {.plugin = Sandbox::contextOf(o_lua).name,
       .paths = pathsAt(o_lua, 1),
       .name = std::string(stringAt(o_lua, 2, "tempFiles.saveAs: the name"))});
  return jobStep(o_lua);
}

}  // namespace

void TempFileBindings::install(lua_State* const o_lua) {
  luaL_newmetatable(o_lua, JOB_TYPE);
  lua_pushcfunction(o_lua, collectJob);
  lua_setfield(o_lua, -2, "__gc");
  lua_pop(o_lua, 1);

  const luaL_Reg functions[] = {entry<tempCreate>("create"),
                                entry<tempRemove>("remove"),
                                entry<tempSaveAs>("saveAs"),
                                {nullptr, nullptr}};
  lua_newtable(o_lua);
  luaL_setfuncs(o_lua, functions, 0);
  lua_setglobal(o_lua, "tempFiles");
}

}  // namespace iv::plugin
