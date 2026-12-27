#include "AdbSourceBindings.h"

#include <algorithm>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "BindingSupport.h"
#include "StreamBindings.h"
#include "iv/options/OptionRules.h"

namespace iv::plugin {
namespace {

#if !defined(__EMSCRIPTEN__)

// plugin.registerAdbSource{ id, title, connect }
int registerAdbSource(lua_State* const o_lua) {
  PluginContext& context = Sandbox::contextOf(o_lua);
  if (!context.loading) {
    fail("plugin.registerAdbSource works while the plugin loads only");
  }
  if (lua_type(o_lua, 1) != LUA_TTABLE) {
    fail("registerAdbSource needs a table");
  }
  lua_settop(o_lua, 1);
  allowOnly(o_lua, 1, {"id", "title", "connect"}, "registerAdbSource");
  AdbSourceSpec spec;
  spec.id = stringField(o_lua, 1, "id", "registerAdbSource").value_or("");
  if (!options::OptionRules::isKey(spec.id)) {
    fail(std::format("registerAdbSource: \"{}\" is not a good id", spec.id));
  }
  if (std::ranges::find(context.registry.adbSources, spec.id,
                        &AdbSourceSpec::id) !=
      context.registry.adbSources.end()) {
    fail(std::format("registerAdbSource: the id \"{}\" is there twice",
                     spec.id));
  }
  spec.title = stringField(o_lua, 1, "title", "registerAdbSource").value_or("");
  if (spec.title.empty()) {
    fail("registerAdbSource: \"title\" is needed");
  }
  if (lua_getfield(o_lua, 1, "connect") != LUA_TFUNCTION) {
    fail("registerAdbSource: \"connect\" must be a function");
  }
  context.adbConnectRefs.push_back(luaL_ref(o_lua, LUA_REGISTRYINDEX));
  context.registry.adbSources.push_back(std::move(spec));
  return 0;
}

#endif

// Puts what went wrong in the plugin log. Nothing of Lua runs here.
void logFailure(lua_State* const o_lua, const std::string_view i_text) {
  Sandbox::contextOf(o_lua).log.add(PLUGIN_LOG_LEVEL_ERROR,
                                    std::format("ADB source: {}", i_text));
}

std::string_view textAt(lua_State* const o_lua, const int32_t i_index) {
  if (lua_type(o_lua, i_index) != LUA_TSTRING) {
    return {};
  }
  size_t size = 0U;
  const char* const text = lua_tolstring(o_lua, i_index, &size);
  return std::string_view(text, size);
}

// After connect: what it gave is on the stack, a helper, or nil and a reason,
// or its error.
int connected(lua_State* const o_lua, const int i_status,
              const lua_KContext /*i_context*/) {
  if (i_status != LUA_OK && i_status != LUA_YIELD) {
    logFailure(o_lua, textAt(o_lua, -1));
    return 0;
  }
  std::shared_ptr<DeviceStream> helper = StreamBindings::takeHelper(o_lua, 1);
  if (!helper) {
    const std::string_view reason = textAt(o_lua, 2);
    logFailure(
        o_lua,
        reason.empty()
            ? std::string("connect must return a helper of helper.spawnProcess")
            : std::format("connect gave no helper: {} {}", reason,
                          textAt(o_lua, 3)));
    return 0;
  }
  PluginContext& context = Sandbox::contextOf(o_lua);
  ProcessHelpers* const port =
      context.helpers != nullptr ? context.helpers->processes : nullptr;
  if (port == nullptr || !port->serveAdb(*helper)) {
    logFailure(o_lua, "the helper ended");
    return 0;
  }
  context.adbHelper = std::move(helper);
  return 0;
}

// The body of the task: its argument is the connect function.
int runConnect(lua_State* const o_lua) {
  constexpr int RESULTS = 3;
  const int status = lua_pcallk(o_lua, 0, RESULTS, 0, 0, connected);
  return connected(o_lua, status, 0);
}

}  // namespace

void AdbSourceBindings::install(lua_State* const o_lua,
                                const int32_t i_plugin) {
#if !defined(__EMSCRIPTEN__)
  const int32_t plugin = lua_absindex(o_lua, i_plugin);
  lua_pushcfunction(o_lua, guarded<registerAdbSource>);
  lua_setfield(o_lua, plugin, "registerAdbSource");
#else
  static_cast<void>(o_lua);
  static_cast<void>(i_plugin);
#endif
}

void AdbSourceBindings::pushConnect(lua_State* const o_lua,
                                    const size_t i_source) {
  const PluginContext& context = Sandbox::contextOf(o_lua);
  lua_pushcfunction(o_lua, runConnect);
  lua_rawgeti(o_lua, LUA_REGISTRYINDEX, context.adbConnectRefs.at(i_source));
}

}  // namespace iv::plugin
