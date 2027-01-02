#include "HelperSourceBindings.h"

#include <algorithm>
#include <array>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "BindingSupport.h"
#include "StreamBindings.h"
#include "iv/options/OptionRules.h"

namespace iv::plugin {
namespace {

// What differs between the sources.
struct SourceText {
  const char* call;  // of the plugin table
  const char* name;  // in the log
};
constexpr std::array<SourceText, HELPER_SOURCE_MAX> TEXTS{
    {{.call = "registerAdbSource", .name = "ADB source"},
     {.call = "registerMirrorSource", .name = "mirror source"}}};

#if !defined(__EMSCRIPTEN__)

// plugin.registerAdbSource{ id, title, connect }, and registerMirrorSource,
// which also takes adbSource.
template <HelperSource KIND>
int registerSource(lua_State* const o_lua) {
  constexpr const char* CALL = TEXTS.at(KIND).call;
  PluginContext& context = Sandbox::contextOf(o_lua);
  if (!context.loading) {
    fail(std::format("plugin.{} works while the plugin loads only", CALL));
  }
  if (lua_type(o_lua, 1) != LUA_TTABLE) {
    fail(std::format("{} needs a table", CALL));
  }
  lua_settop(o_lua, 1);
  HelperSourceSpec spec;
  if constexpr (KIND == HELPER_SOURCE_MIRROR) {
    allowOnly(o_lua, 1, {"id", "title", "connect", "adbSource"}, CALL);
    // Whether the plugin has it is known when it has loaded.
    spec.adbSource = stringField(o_lua, 1, "adbSource", CALL).value_or("");
  } else {
    allowOnly(o_lua, 1, {"id", "title", "connect"}, CALL);
  }
  spec.id = stringField(o_lua, 1, "id", CALL).value_or("");
  if (!options::OptionRules::isKey(spec.id)) {
    fail(std::format("{}: \"{}\" is not a good id", CALL, spec.id));
  }
  std::vector<HelperSourceSpec>& sources =
      context.registry.helperSources.at(KIND);
  if (std::ranges::find(sources, spec.id, &HelperSourceSpec::id) !=
      sources.end()) {
    fail(std::format("{}: the id \"{}\" is there twice", CALL, spec.id));
  }
  spec.title = stringField(o_lua, 1, "title", CALL).value_or("");
  if (spec.title.empty()) {
    fail(std::format("{}: \"title\" is needed", CALL));
  }
  if (lua_getfield(o_lua, 1, "connect") != LUA_TFUNCTION) {
    fail(std::format("{}: \"connect\" must be a function", CALL));
  }
  context.connectRefs.at(KIND).push_back(luaL_ref(o_lua, LUA_REGISTRYINDEX));
  sources.push_back(std::move(spec));
  return 0;
}

#endif

// Puts what went wrong in the plugin log. Nothing of Lua runs here.
void logFailure(lua_State* const o_lua, const HelperSource i_kind,
                const std::string_view i_text) {
  Sandbox::contextOf(o_lua).log.add(
      PLUGIN_LOG_LEVEL_ERROR,
      std::format("{}: {}", TEXTS.at(i_kind).name, i_text));
}

std::string_view textAt(lua_State* const o_lua, const int32_t i_index) {
  if (lua_type(o_lua, i_index) != LUA_TSTRING) {
    return {};
  }
  size_t size = 0U;
  const char* const text = lua_tolstring(o_lua, i_index, &size);
  return std::string_view(text, size);
}

// A helper that serves a source already, and that connect gives again. Null for
// one that ended, and for one that the app has for something else.
std::shared_ptr<DeviceStream> servingHelper(lua_State* const o_lua,
                                            const int32_t i_index) {
  const std::shared_ptr<DeviceStream> given =
      StreamBindings::givenHelper(o_lua, i_index);
  const auto& serving = Sandbox::contextOf(o_lua).sourceHelpers;
  const bool serves = given && given->phase() != STREAM_PHASE_ENDED &&
                      std::ranges::find(serving, given) != serving.end();
  return serves ? given : nullptr;
}

// After connect: what it gave is on the stack, a helper, or nil and a reason,
// or its error.
int connected(lua_State* const o_lua, const int i_status,
              const lua_KContext i_context) {
  const auto kind = static_cast<HelperSource>(i_context);
  PluginContext& context = Sandbox::contextOf(o_lua);
  if (i_status != LUA_OK && i_status != LUA_YIELD) {
    logFailure(o_lua, kind, textAt(o_lua, -1));
    return 0;
  }
  std::shared_ptr<DeviceStream> helper = StreamBindings::takeHelper(o_lua, 1);
  if (!helper) {
    helper = servingHelper(o_lua, 1);
  }
  if (!helper) {
    const std::string_view reason = textAt(o_lua, 2);
    logFailure(o_lua, kind,
               reason.empty() ? std::string("connect must return a helper of "
                                            "helper.spawnProcess that runs")
                              : std::format("connect gave no helper: {} {}",
                                            reason, textAt(o_lua, 3)));
    return 0;
  }
  ProcessHelpers* const port =
      context.helpers != nullptr ? context.helpers->processes : nullptr;
  const bool serves = port != nullptr && (kind == HELPER_SOURCE_MIRROR
                                              ? port->serveMirrors(*helper)
                                              : port->serveAdb(*helper));
  if (!serves) {
    logFailure(o_lua, kind, "the helper ended");
    return 0;
  }
  context.sourceHelpers.at(kind) = std::move(helper);
  return 0;
}

// The body of the task: its argument is the connect function.
template <HelperSource KIND>
int runConnect(lua_State* const o_lua) {
  constexpr int RESULTS = 3;
  const int status = lua_pcallk(o_lua, 0, RESULTS, 0, KIND, connected);
  return connected(o_lua, status, KIND);
}

}  // namespace

void HelperSourceBindings::install(lua_State* const o_lua,
                                   const int32_t i_plugin) {
#if !defined(__EMSCRIPTEN__)
  const int32_t plugin = lua_absindex(o_lua, i_plugin);
  lua_pushcfunction(o_lua, guarded<registerSource<HELPER_SOURCE_ADB>>);
  lua_setfield(o_lua, plugin, TEXTS.at(HELPER_SOURCE_ADB).call);
  lua_pushcfunction(o_lua, guarded<registerSource<HELPER_SOURCE_MIRROR>>);
  lua_setfield(o_lua, plugin, TEXTS.at(HELPER_SOURCE_MIRROR).call);
#else
  static_cast<void>(o_lua);
  static_cast<void>(i_plugin);
#endif
}

void HelperSourceBindings::pushConnect(lua_State* const o_lua,
                                       const HelperSource i_kind,
                                       const size_t i_source) {
  const PluginContext& context = Sandbox::contextOf(o_lua);
  lua_pushcfunction(o_lua, i_kind == HELPER_SOURCE_MIRROR
                               ? runConnect<HELPER_SOURCE_MIRROR>
                               : runConnect<HELPER_SOURCE_ADB>);
  lua_rawgeti(o_lua, LUA_REGISTRYINDEX,
              context.connectRefs.at(i_kind).at(i_source));
}

}  // namespace iv::plugin
