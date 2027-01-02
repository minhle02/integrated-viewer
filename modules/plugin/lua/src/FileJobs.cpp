#include "FileJobs.h"

#include <new>

#include "BindingSupport.h"

namespace iv::plugin {
namespace {

constexpr const char* JOB_TYPE = "iv.plugin.FileJob";

int collectJob(lua_State* const o_lua) {
  if (auto* const job = static_cast<FileJobs::Job*>(lua_touserdata(o_lua, 1))) {
    job->~shared_ptr();
  }
  return 0;
}

}  // namespace

void FileJobs::install(lua_State* const o_lua) {
  luaL_newmetatable(o_lua, JOB_TYPE);
  lua_pushcfunction(o_lua, collectJob);
  lua_setfield(o_lua, -2, "__gc");
  lua_pop(o_lua, 1);
}

FileJobs::Job& FileJobs::push(lua_State* const o_lua) {
  void* const memory = lua_newuserdatauv(o_lua, sizeof(Job), 0);
  Job* const job = new (memory) Job{};
  luaL_setmetatable(o_lua, JOB_TYPE);
  return *job;
}

int FileJobs::wait(lua_State* const o_lua) {
  {
    const Job& job = *static_cast<const Job*>(
        luaL_checkudata(o_lua, lua_gettop(o_lua), JOB_TYPE));
    if (job->done) {
      if (!job->error.empty()) {
        lua_pushnil(o_lua);
        pushText(o_lua, job->error);
        return 2;
      }
      if (job->list) {
        lua_newtable(o_lua);
        lua_Integer at = 0;
        for (const std::string& each : *job->list) {
          pushText(o_lua, each);
          lua_rawseti(o_lua, -2, ++at);
        }
      } else if (job->text.empty()) {
        lua_pushboolean(o_lua, 1);
      } else {
        pushText(o_lua, job->text);
      }
      return 1;
    }
    runningTask(o_lua, "this call").wait = FileWait{job};
  }
  return lua_yieldk(o_lua, 0, 0, again<FileJobs::wait>);
}

}  // namespace iv::plugin
