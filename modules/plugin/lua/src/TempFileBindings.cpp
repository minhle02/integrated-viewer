#include "TempFileBindings.h"

#include <cstdint>
#include <string>
#include <vector>

#include "BindingSupport.h"
#include "FileJobs.h"
#include "iv/plugin/core/TempFiles.h"

namespace iv::plugin {
namespace {

TempFiles* tempOf(lua_State* const o_lua) {
  const PluginChannels* const channels = Sandbox::contextOf(o_lua).channels;
  return channels != nullptr ? channels->temp : nullptr;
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
  FileJobs::Job& job = FileJobs::push(o_lua);
  job = files->create(
      {.plugin = Sandbox::contextOf(o_lua).name,
       .name = std::string(stringAt(o_lua, 1, "tempFiles.create: the name"))});
  return FileJobs::wait(o_lua);
}

// tempFiles.list(): the paths, or nil and the reason.
int tempList(lua_State* const o_lua) {
  runningTask(o_lua, "tempFiles.list");
  TempFiles* const files = tempOf(o_lua);
  if (files == nullptr) {
    return pushRefusal(o_lua, "no temporary files");
  }
  lua_settop(o_lua, 0);
  FileJobs::Job& job = FileJobs::push(o_lua);
  job = files->list(Sandbox::contextOf(o_lua).name);
  return FileJobs::wait(o_lua);
}

// tempFiles.remove(path): true, or nil and the reason.
int tempRemove(lua_State* const o_lua) {
  runningTask(o_lua, "tempFiles.remove");
  TempFiles* const files = tempOf(o_lua);
  if (files == nullptr) {
    return pushRefusal(o_lua, "no temporary files");
  }
  lua_settop(o_lua, 1);
  FileJobs::Job& job = FileJobs::push(o_lua);
  job = files->remove(
      {.plugin = Sandbox::contextOf(o_lua).name,
       .path = std::string(stringAt(o_lua, 1, "tempFiles.remove: the path"))});
  return FileJobs::wait(o_lua);
}

// tempFiles.saveAs(paths, name): the name of the file, or nil and the reason.
int tempSaveAs(lua_State* const o_lua) {
  runningTask(o_lua, "tempFiles.saveAs");
  TempFiles* const files = tempOf(o_lua);
  if (files == nullptr) {
    return pushRefusal(o_lua, "no temporary files");
  }
  lua_settop(o_lua, 2);
  FileJobs::Job& job = FileJobs::push(o_lua);
  job = files->saveAs(
      {.plugin = Sandbox::contextOf(o_lua).name,
       .paths = pathsAt(o_lua, 1),
       .name = std::string(stringAt(o_lua, 2, "tempFiles.saveAs: the name"))});
  return FileJobs::wait(o_lua);
}

}  // namespace

void TempFileBindings::install(lua_State* const o_lua) {
  FileJobs::install(o_lua);

  const luaL_Reg functions[] = {entry<tempCreate>("create"),
                                entry<tempList>("list"),
                                entry<tempRemove>("remove"),
                                entry<tempSaveAs>("saveAs"),
                                {nullptr, nullptr}};
  lua_newtable(o_lua);
  luaL_setfuncs(o_lua, functions, 0);
  lua_setglobal(o_lua, "tempFiles");
}

}  // namespace iv::plugin
