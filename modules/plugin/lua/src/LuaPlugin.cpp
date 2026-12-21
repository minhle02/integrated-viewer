#include "iv/plugin/lua/LuaPlugin.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>

#include "Bindings.h"
#include "LuaApi.h"
#include "PluginContext.h"
#include "Sandbox.h"
#include "iv/base/Log.h"

namespace iv::plugin {

struct LuaPlugin::Impl {
  Manifest manifest;
  Limits limits;
  PluginContext context;
  lua_State* lua = nullptr;
  std::optional<base::Error> error;
  std::shared_ptr<Component> root;

  Impl() = default;
  Impl(const Impl&) = delete;
  Impl& operator=(const Impl&) = delete;
  ~Impl() { closeState(); }

  void closeState() {
    context.execs.clear();  // the functions go with the state
    if (lua != nullptr) {
      Sandbox::close(lua);
      lua = nullptr;
    }
  }

  // Turns the plugin off. Its state goes, and with it the memory.
  void fail(std::string i_message, const base::ErrorCode i_code) {
    IV_LOG_WARNING("plugin {} stopped: {}", manifest.id, i_message);
    error = base::Error{i_code, std::move(i_message)};
    closeState();
  }

  void failScript(std::string i_message) {
    fail(std::move(i_message), base::ERROR_CODE_INVALID_ARGUMENT);
  }

  bool isOn() const { return !error && lua != nullptr; }

  // The entry script, run once: it builds the tree.
  void run(const std::filesystem::path& i_folder) {
    std::ifstream stream(i_folder / manifest.entry, std::ios::binary);
    if (!stream) {
      fail(std::format("{} is not in the plugin's folder", manifest.entry),
           base::ERROR_CODE_NOT_FOUND);
      return;
    }
    const std::string text{std::istreambuf_iterator<char>(stream),
                           std::istreambuf_iterator<char>()};
    lua = Sandbox::open(context);
    if (lua == nullptr) {
      fail("Lua did not start", base::ERROR_CODE_UNKNOWN);
      return;
    }
    context.loading = true;
    lua_pushcfunction(lua, [](lua_State* const o_state) {
      Bindings::install(o_state);
      return 0;
    });
    if (auto message = Sandbox::call(lua, 0, 0)) {
      failScript(std::move(*message));
      return;
    }
    if (auto message = Sandbox::loadText(lua, text, manifest.entry)) {
      failScript(std::move(*message));
      return;
    }
    if (auto message = Sandbox::call(lua, 0, 0)) {
      failScript(std::move(*message));
      return;
    }
    context.loading = false;
    root = Bindings::rootOf(lua);
  }
};

LuaPlugin::LuaPlugin(std::unique_ptr<Impl> i_impl)
    : m_impl(std::move(i_impl)) {}

LuaPlugin::~LuaPlugin() = default;

std::unique_ptr<LuaPlugin> LuaPlugin::load(
    const Manifest& i_manifest, const std::filesystem::path& i_folder,
    const Limits& i_limits) {
  auto impl = std::make_unique<Impl>();
  impl->manifest = i_manifest;
  impl->limits = i_limits;
  impl->context.id = i_manifest.id;
  impl->context.folder = i_folder;
  impl->context.memoryLimit = i_limits.memoryBytes;
  impl->context.hooksPerCall = std::max<int64_t>(
      1, static_cast<int64_t>(i_limits.instructions) / Sandbox::HOOK_STEP);
  if (!ManifestParser::isSupported(i_manifest.api)) {
    impl->fail(std::format("This plugin needs plugin API {}. This app has {}.",
                           i_manifest.api, PLUGIN_API_VERSION),
               base::ERROR_CODE_INVALID_ARGUMENT);
  } else {
    impl->run(i_folder);
  }
  if (!impl->root) {
    // Off at load: a column with nothing in it.
    impl->root = Bindings::rootOf(nullptr);
  }
  return std::unique_ptr<LuaPlugin>(new LuaPlugin(std::move(impl)));
}

std::unique_ptr<LuaPlugin> LuaPlugin::broken(const Manifest& i_manifest,
                                             base::Error i_error) {
  auto impl = std::make_unique<Impl>();
  impl->manifest = i_manifest;
  impl->fail(std::move(i_error.message), i_error.code);
  impl->root = Bindings::rootOf(nullptr);
  return std::unique_ptr<LuaPlugin>(new LuaPlugin(std::move(impl)));
}

const Manifest& LuaPlugin::manifest() const { return m_impl->manifest; }

const std::optional<base::Error>& LuaPlugin::error() const {
  return m_impl->error;
}

const Component& LuaPlugin::root() const { return *m_impl->root; }

void LuaPlugin::call(const FunctionRef& i_function, PluginDevice& o_device,
                     const CallArgs& i_args) {
  Impl& impl = *m_impl;
  if (!impl.isOn()) {
    return;
  }
  lua_State* const lua = impl.lua;
  impl.context.device = &o_device;
  lua_rawgeti(lua, LUA_REGISTRYINDEX, i_function.id);
  Bindings::pushDev(lua);
  int32_t count = 1;
  switch (i_args.kind) {
    case CALL_KIND_PRESS:
    case CALL_KIND_RELEASE:
      lua_pushboolean(lua, i_args.kind == CALL_KIND_PRESS ? 1 : 0);
      count = 2;
      break;
    case CALL_KIND_ROTATE:
      lua_pushinteger(lua, i_args.steps);
      count = 2;
      break;
    case CALL_KIND_NUDGE:
      lua_pushstring(lua, Bindings::nameOfDirection(i_args.direction));
      lua_pushboolean(lua, i_args.pressed ? 1 : 0);
      count = 3;
      break;
    case CALL_KIND_PLAIN:
      break;
    case CALL_KIND_DIRECTION:
      lua_pushstring(lua, Bindings::nameOfDirection(i_args.direction));
      count = 2;
      break;
    case CALL_KIND_VALUE:
      if (i_args.whole) {
        lua_pushinteger(lua, static_cast<lua_Integer>(std::llround(i_args.value)));
      } else {
        lua_pushnumber(lua, i_args.value);
      }
      count = 2;
      break;
    case CALL_KIND_MAX:
      break;
  }
  auto message = Sandbox::call(lua, count, 0);
  impl.context.device = nullptr;
  if (message) {
    impl.failScript(std::move(*message));
  }
}

bool LuaPlugin::finishExec(const ExecDone& i_done, PluginDevice& o_device) {
  Impl& impl = *m_impl;
  const auto waiting = impl.context.execs.find(i_done.ticket);
  if (waiting == impl.context.execs.end()) {
    return false;
  }
  const int reference = waiting->second;
  impl.context.execs.erase(waiting);
  if (!impl.isOn()) {
    return true;
  }
  lua_State* const lua = impl.lua;
  impl.context.device = &o_device;
  lua_rawgeti(lua, LUA_REGISTRYINDEX, reference);
  luaL_unref(lua, LUA_REGISTRYINDEX, reference);
  int32_t count = 1;
  if (i_done.status == EXEC_STATUS_OK) {
    lua_pushlstring(lua, i_done.output.data(), i_done.output.size());
  } else {
    const char* reason = "failed";
    if (i_done.status == EXEC_STATUS_TIMEOUT) {
      reason = "timeout";
    } else if (i_done.status == EXEC_STATUS_NO_DEVICE) {
      reason = "no device";
    }
    lua_pushnil(lua);
    lua_pushstring(lua, reason);
    count = 2;
  }
  auto message = Sandbox::call(lua, count, 0);
  impl.context.device = nullptr;
  if (message) {
    impl.failScript(std::move(*message));
  }
  return true;
}

void LuaPlugin::drawCustom(const Custom& i_custom, CustomCanvas& o_canvas,
                           PluginDevice& o_device) {
  Impl& impl = *m_impl;
  if (!impl.isOn()) {
    return;
  }
  lua_State* const lua = impl.lua;
  impl.context.device = &o_device;
  impl.context.canvas = &o_canvas;
  lua_rawgeti(lua, LUA_REGISTRYINDEX, i_custom.draw.id);
  Bindings::pushUi(lua);
  Bindings::pushDev(lua);
  auto message = Sandbox::call(lua, 2, 0);
  impl.context.device = nullptr;
  impl.context.canvas = nullptr;
  if (message) {
    impl.failScript(std::move(*message));
  }
}

void LuaPlugin::releaseCustom(const Custom& i_custom, PluginDevice& o_device) {
  Impl& impl = *m_impl;
  if (!impl.isOn() || !i_custom.releaseAll) {
    return;
  }
  lua_State* const lua = impl.lua;
  impl.context.device = &o_device;
  lua_rawgeti(lua, LUA_REGISTRYINDEX, i_custom.releaseAll->id);
  Bindings::pushDev(lua);
  auto message = Sandbox::call(lua, 1, 0);
  impl.context.device = nullptr;
  if (message) {
    impl.failScript(std::move(*message));
  }
}

uint64_t LuaPlugin::memoryUsed() const { return m_impl->context.memoryUsed; }

}  // namespace iv::plugin
