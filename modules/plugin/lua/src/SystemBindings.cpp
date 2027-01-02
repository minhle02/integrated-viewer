#include "SystemBindings.h"

#include <string>

#include "BindingSupport.h"
#include "FileJobs.h"

namespace iv::plugin {
namespace {

SystemAccess* systemOf(lua_State* const o_lua) {
  const PluginChannels* const channels = Sandbox::contextOf(o_lua).channels;
  return channels != nullptr ? channels->system : nullptr;
}

// dialog.chooseSaveFile(name): the path, or nil and the reason.
int chooseSaveFile(lua_State* const o_lua) {
  runningTask(o_lua, "dialog.chooseSaveFile");
  SystemAccess* const system = systemOf(o_lua);
  if (system == nullptr) {
    return pushRefusal(o_lua, "no dialog");
  }
  lua_settop(o_lua, 1);
  FileJobs::Job& job = FileJobs::push(o_lua);
  job = system->chooseSaveFile(
      std::string(stringAt(o_lua, 1, "dialog.chooseSaveFile: the name")));
  return FileJobs::wait(o_lua);
}

// system.openUrl(url): true, or nil and the reason.
int openUrl(lua_State* const o_lua) {
  runningTask(o_lua, "system.openUrl");
  const std::string url(stringAt(o_lua, 1, "system.openUrl: the URL"));
  SystemAccess* const system = systemOf(o_lua);
  if (system == nullptr) {
    return pushRefusal(o_lua, "blocked");
  }
  if (const auto opened = system->openUrl(url); !opened) {
    lua_pushnil(o_lua);
    pushText(o_lua, opened.error());
    return 2;
  }
  lua_pushboolean(o_lua, 1);
  return 1;
}

// What system.platform gives.
const char* platformName() {
#if defined(__EMSCRIPTEN__)
  return "web";
#elif defined(_WIN32)
  return "windows";
#elif defined(__APPLE__)
  return "macos";
#else
  return "linux";
#endif
}

}  // namespace

void SystemBindings::install(lua_State* const o_lua) {
  lua_newtable(o_lua);
  lua_pushstring(o_lua, platformName());
  lua_setfield(o_lua, -2, "platform");
  lua_pushcfunction(o_lua, guarded<openUrl>);
  lua_setfield(o_lua, -2, "openUrl");
  lua_setglobal(o_lua, "system");

  lua_getglobal(o_lua, "dialog");
  lua_pushcfunction(o_lua, guarded<chooseSaveFile>);
  lua_setfield(o_lua, -2, "chooseSaveFile");
  lua_pop(o_lua, 1);
}

}  // namespace iv::plugin
