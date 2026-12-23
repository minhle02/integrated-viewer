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
#include "StreamBindings.h"
#include "TaskScheduler.h"
#include "iv/base/Log.h"

namespace iv::plugin {
namespace {

// Makes a task of the function under its arguments on the stack, in protected
// mode. Gives its id, or nil if too many tasks live.
int createTask(lua_State* const o_lua) {
  const std::optional<uint64_t> id =
      Sandbox::contextOf(o_lua).scheduler->create(o_lua, lua_gettop(o_lua) - 1);
  if (!id) {
    return 0;
  }
  lua_pushinteger(o_lua, static_cast<lua_Integer>(*id));
  return 1;
}

// Pushes the arguments of a function action after dev. Gives their count.
int32_t pushArgs(lua_State* const o_lua, const CallArgs& i_args) {
  switch (i_args.kind) {
    case CALL_KIND_PRESS:
    case CALL_KIND_RELEASE:
      lua_pushboolean(o_lua, i_args.kind == CALL_KIND_PRESS ? 1 : 0);
      return 1;
    case CALL_KIND_ROTATE:
      lua_pushinteger(o_lua, i_args.steps);
      return 1;
    case CALL_KIND_NUDGE:
      lua_pushstring(o_lua, Bindings::nameOfDirection(i_args.direction));
      lua_pushboolean(o_lua, i_args.pressed ? 1 : 0);
      return 2;
    case CALL_KIND_DIRECTION:
      lua_pushstring(o_lua, Bindings::nameOfDirection(i_args.direction));
      return 1;
    case CALL_KIND_VALUE:
      if (i_args.whole) {
        lua_pushinteger(o_lua,
                        static_cast<lua_Integer>(std::llround(i_args.value)));
      } else {
        lua_pushnumber(o_lua, i_args.value);
      }
      return 1;
    case CALL_KIND_PLAIN:
    case CALL_KIND_MAX:
      break;
  }
  return 0;
}

// The call of overlay.onInput: the function, and the event as a light
// userdata. The event's table is made here, where an error is caught.
int callWatch(lua_State* const o_lua) {
  const auto* const event =
      static_cast<const PointerEvent*>(lua_touserdata(o_lua, 2));
  lua_settop(o_lua, 1);
  Bindings::pushEvent(o_lua, *event);
  lua_call(o_lua, 1, 0);
  return 0;
}

}  // namespace

struct LuaPlugin::Impl {
  Manifest manifest;
  Limits limits;
  PluginContext context;
  lua_State* lua = nullptr;
  std::optional<base::Error> error;
  std::shared_ptr<Component> root;
  std::unique_ptr<TaskScheduler> scheduler;

  Impl() = default;
  Impl(const Impl&) = delete;
  Impl& operator=(const Impl&) = delete;
  ~Impl() { closeState(); }

  void closeState() {
    context.execs.clear();  // the functions go with the state
    // The plugin's shapes and capture go with it.
    if (context.scene != nullptr) {
      context.scene->dropSlot(context.slot);
      context.scene = nullptr;
    }
    if (scheduler) {
      scheduler->close();
    }
    if (lua != nullptr) {
      Sandbox::close(lua);
      lua = nullptr;
    }
    scheduler.reset();
    context.scheduler = nullptr;
    context.currentTask = nullptr;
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

  // Each finger and key that the plugin holds down goes up.
  void release(PluginDevice& o_device) {
    for (const auto& [finger, point] : context.fingersDown) {
      o_device.touch(TOUCH_ACTION_UP, point.x, point.y,
                     uint64_t{context.slot} * FINGER_COUNT + finger);
    }
    for (const uint32_t code : context.keysDown) {
      o_device.key(KEY_ACTION_UP, code);
    }
    context.fingersDown.clear();
    context.keysDown.clear();
    StreamBindings::closeAll(context);
  }

  // An error of a call with a device: the plugin is off, then what it holds
  // down goes up.
  void failAt(std::string i_message, PluginDevice& o_device) {
    failScript(std::move(i_message));
    release(o_device);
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
    scheduler = std::make_unique<TaskScheduler>(lua, context, limits.tasks);
    context.scheduler = scheduler.get();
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
    const Limits& i_limits, const PluginPlace& i_place) {
  auto impl = std::make_unique<Impl>();
  impl->manifest = i_manifest;
  impl->limits = i_limits;
  impl->context.slot = i_place.slot;
  if (i_manifest.api >= 2U) {
    impl->context.scene = i_place.scene;
    impl->context.assets = i_place.assets;
    impl->context.assetNames = i_manifest.assets;
  }
  impl->context.id = i_manifest.id;
  impl->context.folder = i_folder;
  impl->context.api = i_manifest.api;
  impl->context.taskTime = i_limits.taskTime;
  impl->context.clock =
      i_limits.clock ? i_limits.clock : std::function<TimePoint()>([] {
        return std::chrono::steady_clock::now();
      });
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

std::optional<uint64_t> LuaPlugin::call(const FunctionRef& i_function,
                                        PluginDevice& o_device,
                                        const CallArgs& i_args) {
  Impl& impl = *m_impl;
  if (!impl.isOn()) {
    return std::nullopt;
  }
  lua_State* const lua = impl.lua;
  lua_pushcfunction(lua, createTask);
  lua_rawgeti(lua, LUA_REGISTRYINDEX, i_function.id);
  Bindings::pushDev(lua);
  const int32_t count = 2 + pushArgs(lua, i_args);
  if (auto message = Sandbox::call(lua, count, 1)) {
    impl.failAt(std::move(*message), o_device);
    return std::nullopt;
  }
  if (lua_isnil(lua, -1)) {
    lua_pop(lua, 1);
    IV_LOG_WARNING("plugin {}: too many tasks, an event is dropped",
                   impl.manifest.id);
    return std::nullopt;
  }
  const auto id = static_cast<uint64_t>(lua_tointeger(lua, -1));
  lua_pop(lua, 1);
  impl.context.device = &o_device;
  impl.context.budgetEnd = impl.context.clock() + impl.limits.slice;
  auto message = impl.scheduler->run(id);
  impl.context.device = nullptr;
  if (message) {
    impl.failAt(std::move(*message), o_device);
    return std::nullopt;
  }
  return runs(id) ? std::optional<uint64_t>(id) : std::nullopt;
}

bool LuaPlugin::runs(const uint64_t i_task) const {
  const Impl& impl = *m_impl;
  return impl.isOn() && impl.scheduler && impl.scheduler->lives(i_task);
}

void LuaPlugin::cancel(const uint64_t i_task, PluginDevice& o_device) {
  Impl& impl = *m_impl;
  if (!runs(i_task)) {
    return;
  }
  impl.context.device = &o_device;
  auto error = impl.scheduler->cancel(i_task, impl.lua);
  impl.context.device = nullptr;
  if (error) {
    impl.failAt(std::move(*error), o_device);
  }
}

bool LuaPlugin::finishExec(const ExecDone& i_done, PluginDevice& o_device) {
  Impl& impl = *m_impl;
  const auto waiting = impl.context.execs.find(i_done.ticket);
  if (waiting == impl.context.execs.end()) {
    return impl.scheduler && impl.scheduler->deliverExec(i_done);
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
    impl.failAt(std::move(*message), o_device);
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
    impl.failAt(std::move(*message), o_device);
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
    impl.failAt(std::move(*message), o_device);
  }
}

void LuaPlugin::tick(PluginDevice& o_device, const TimePoint i_budgetEnd,
                     const TickInput& i_input) {
  Impl& impl = *m_impl;
  impl.context.ready = i_input.ready;
  impl.context.display = i_input.display;
  if (!i_input.ready) {
    impl.context.fingersDown.clear();
    impl.context.keysDown.clear();
  }
  if (!impl.isOn()) {
    return;
  }
  impl.context.device = &o_device;
  auto message = impl.scheduler->tick(i_budgetEnd);
  impl.context.device = nullptr;
  if (message) {
    impl.failAt(std::move(*message), o_device);
  }
}

std::optional<TimePoint> LuaPlugin::nextWake() const {
  const Impl& impl = *m_impl;
  if (!impl.isOn()) {
    return std::nullopt;
  }
  return impl.scheduler->nextWake();
}

void LuaPlugin::stop(PluginDevice& o_device) {
  Impl& impl = *m_impl;
  if (impl.isOn()) {
    impl.context.device = &o_device;
    impl.scheduler->cancelAll();
    impl.context.device = nullptr;
  }
  impl.release(o_device);
}

void LuaPlugin::watch(const PointerEvent& i_event, PluginDevice& o_device) {
  Impl& impl = *m_impl;
  if (!impl.isOn() || impl.context.inputRef == PluginContext::NO_REF) {
    return;
  }
  lua_State* const lua = impl.lua;
  // The table of the event is made in the protected call.
  lua_pushcfunction(lua, callWatch);
  lua_rawgeti(lua, LUA_REGISTRYINDEX, impl.context.inputRef);
  lua_pushlightuserdata(lua, const_cast<PointerEvent*>(&i_event));
  impl.context.device = &o_device;
  auto message = Sandbox::call(lua, 2, 0);
  impl.context.device = nullptr;
  if (message) {
    impl.failAt(std::move(*message), o_device);
  }
}

void LuaPlugin::resized(const ScreenInfo& i_display) {
  Impl& impl = *m_impl;
  if (!impl.isOn() || impl.context.resizeRef == PluginContext::NO_REF) {
    return;
  }
  lua_State* const lua = impl.lua;
  lua_pushcfunction(lua, createTask);
  lua_rawgeti(lua, LUA_REGISTRYINDEX, impl.context.resizeRef);
  lua_pushinteger(lua, i_display.width);
  lua_pushinteger(lua, i_display.height);
  if (auto message = Sandbox::call(lua, 3, 1)) {
    impl.failScript(std::move(*message));
    return;
  }
  if (lua_isnil(lua, -1)) {
    IV_LOG_WARNING("plugin {}: too many tasks, overlay.onResize is dropped",
                   impl.manifest.id);
  }
  lua_pop(lua, 1);
}

uint64_t LuaPlugin::memoryUsed() const { return m_impl->context.memoryUsed; }

size_t LuaPlugin::taskCount() const {
  const Impl& impl = *m_impl;
  return impl.scheduler ? impl.scheduler->liveCount() : 0U;
}

}  // namespace iv::plugin
