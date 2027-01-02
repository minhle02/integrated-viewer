#include "iv/plugin/lua/LuaPlugin.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>

#include "Bindings.h"
#include "ComponentBindings.h"
#include "HelperSourceBindings.h"
#include "LogFieldBindings.h"
#include "LogPaintBindings.h"
#include "LogSourceBindings.h"
#include "LuaApi.h"
#include "OptionBindings.h"
#include "PluginContext.h"
#include "Sandbox.h"
#include "StreamBindings.h"
#include "TaskScheduler.h"
#include "iv/base/Log.h"
#include "iv/options/OptionRules.h"

namespace iv::plugin {
namespace {

// Makes a task of the function under its arguments on the stack, in protected
// mode, for the owner of the call. Gives its id, or nil if too many tasks live.
int createTask(lua_State* const o_lua) {
  const PluginContext& context = Sandbox::contextOf(o_lua);
  const std::optional<uint64_t> id = context.scheduler->create(
      o_lua, lua_gettop(o_lua) - 1, context.callOwner);
  if (!id) {
    return 0;
  }
  lua_pushinteger(o_lua, static_cast<lua_Integer>(*id));
  return 1;
}

// Pushes the arguments of a function action. Gives their count.
int32_t pushArgs(lua_State* const o_lua, const CallArgs& i_args) {
  switch (i_args.kind) {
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

// The start of a card: build(card, scrcpyChannel) as a task of the card.
struct CardStart {
  std::shared_ptr<Component> root;
  MirrorSlot slot = MIRROR_SLOT_FIRST;
};

// Makes the task of a card's build, in protected mode. The argument is the
// CardStart, as a light userdata. Gives the id, or nil if too many tasks live.
int createCardTask(lua_State* const o_lua) {
  const auto* const start =
      static_cast<const CardStart*>(lua_touserdata(o_lua, 1));
  const PluginContext& context = Sandbox::contextOf(o_lua);
  lua_settop(o_lua, 0);
  lua_rawgeti(o_lua, LUA_REGISTRYINDEX, context.cardBuildRef);
  Bindings::pushCard(o_lua, start->root);
  Bindings::pushScrcpyChannel(o_lua, start->slot);
  const std::optional<uint64_t> id =
      context.scheduler->create(o_lua, 2, ownerOfCard(start->slot));
  if (!id) {
    return 0;
  }
  lua_pushinteger(o_lua, static_cast<lua_Integer>(*id));
  return 1;
}

// An option that the user changed, for options.onChanged.
struct ChangedOption {
  std::string_view key;
  const options::OptionValue* value = nullptr;
};

// Makes the task of options.onChanged(key, value), in protected mode. The
// argument is the ChangedOption, as a light userdata. Gives the id, or nil if
// too many tasks live.
int createChangedTask(lua_State* const o_lua) {
  const auto* const changed =
      static_cast<const ChangedOption*>(lua_touserdata(o_lua, 1));
  const PluginContext& context = Sandbox::contextOf(o_lua);
  lua_settop(o_lua, 0);
  lua_rawgeti(o_lua, LUA_REGISTRYINDEX, context.changedRef);
  lua_pushlstring(o_lua, changed->key.data(), changed->key.size());
  OptionBindings::pushValue(o_lua, *changed->value);
  const std::optional<uint64_t> id =
      context.scheduler->create(o_lua, 2, TASK_OWNER_PLUGIN);
  if (!id) {
    return 0;
  }
  lua_pushinteger(o_lua, static_cast<lua_Integer>(*id));
  return 1;
}

// Makes the task of plugin.onStart or of config.onChanged, in protected mode.
// The argument is the reference of the function, as a light userdata. Gives the
// id, or nil if too many tasks live.
int createPlainTask(lua_State* const o_lua) {
  const int ref = *static_cast<const int*>(lua_touserdata(o_lua, 1));
  const PluginContext& context = Sandbox::contextOf(o_lua);
  lua_settop(o_lua, 0);
  lua_rawgeti(o_lua, LUA_REGISTRYINDEX, ref);
  const std::optional<uint64_t> id =
      context.scheduler->create(o_lua, 0, TASK_OWNER_PLUGIN);
  if (!id) {
    return 0;
  }
  lua_pushinteger(o_lua, static_cast<lua_Integer>(*id));
  return 1;
}

// A task of a rail page: the function, with the page. The page's userdata is
// made here, where an error is caught.
struct PageCall {
  size_t page = 0U;
  FunctionRef function;
};

int createPageTask(lua_State* const o_lua) {
  const auto* const call =
      static_cast<const PageCall*>(lua_touserdata(o_lua, 1));
  const PluginContext& context = Sandbox::contextOf(o_lua);
  lua_settop(o_lua, 0);
  lua_rawgeti(o_lua, LUA_REGISTRYINDEX, call->function.id);
  ComponentBindings::pushPage(o_lua, call->page);
  const std::optional<uint64_t> id =
      context.scheduler->create(o_lua, 1, TASK_OWNER_PLUGIN);
  if (!id) {
    return 0;
  }
  lua_pushinteger(o_lua, static_cast<lua_Integer>(*id));
  return 1;
}

// The task of a handler of a component: the function, with the value of the
// event, if it has one.
struct EventCall {
  FunctionRef function;
  const ComponentValue* value = nullptr;
};

int createEventTask(lua_State* const o_lua) {
  const auto* const call =
      static_cast<const EventCall*>(lua_touserdata(o_lua, 1));
  const PluginContext& context = Sandbox::contextOf(o_lua);
  lua_settop(o_lua, 0);
  lua_rawgeti(o_lua, LUA_REGISTRYINDEX, call->function.id);
  const int32_t count = ComponentBindings::pushValue(o_lua, *call->value);
  const std::optional<uint64_t> id =
      context.scheduler->create(o_lua, count, TASK_OWNER_PLUGIN);
  if (!id) {
    return 0;
  }
  lua_pushinteger(o_lua, static_cast<lua_Integer>(*id));
  return 1;
}

// A source of a plugin: its index among those of its kind.
struct SourceRef {
  HelperSource kind = HELPER_SOURCE_ADB;
  size_t index = 0U;
};

// Makes the task of the connect function of a source, in protected mode. The
// argument is the SourceRef, as a light userdata. Gives the id, or nil if too
// many tasks live.
int createConnectTask(lua_State* const o_lua) {
  const SourceRef source =
      *static_cast<const SourceRef*>(lua_touserdata(o_lua, 1));
  const PluginContext& context = Sandbox::contextOf(o_lua);
  lua_settop(o_lua, 0);
  HelperSourceBindings::pushConnect(o_lua, source.kind, source.index);
  const std::optional<uint64_t> id =
      context.scheduler->create(o_lua, 1, TASK_OWNER_PLUGIN);
  if (!id) {
    return 0;
  }
  lua_pushinteger(o_lua, static_cast<lua_Integer>(*id));
  return 1;
}

// Makes the task of onClosed of a source of logs, in protected mode. The
// argument is the LogSourceClosed, as a light userdata. Gives the id, or nil if
// too many tasks live.
int createClosedTask(lua_State* const o_lua) {
  const auto* const closed =
      static_cast<const LogSourceClosed*>(lua_touserdata(o_lua, 1));
  lua_settop(o_lua, 0);
  LogSourceBindings::pushClosed(o_lua, *closed);
  const std::optional<uint64_t> id =
      Sandbox::contextOf(o_lua).scheduler->create(o_lua, 1, TASK_OWNER_PLUGIN);
  if (!id) {
    return 0;
  }
  lua_pushinteger(o_lua, static_cast<lua_Integer>(*id));
  return 1;
}

// Makes the task of onSave of a source of logs, in protected mode. The argument
// is the LogSaveStart, as a light userdata. Gives the id, or nil if too many
// tasks live.
int createSaveTask(lua_State* const o_lua) {
  const auto* const start =
      static_cast<const LogSaveStart*>(lua_touserdata(o_lua, 1));
  lua_settop(o_lua, 0);
  const int32_t count = LogSourceBindings::pushSave(o_lua, *start);
  const std::optional<uint64_t> id =
      Sandbox::contextOf(o_lua).scheduler->create(o_lua, count,
                                                  TASK_OWNER_PLUGIN);
  if (!id) {
    return 0;
  }
  lua_pushinteger(o_lua, static_cast<lua_Integer>(*id));
  return 1;
}

// The call of onInput of an overlay: the function, and the event as a light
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
  std::unique_ptr<TaskScheduler> scheduler;
  // The user turned the plugin off: it never loaded.
  bool off = false;
  // The task of connect of a source of ADB, while it runs.
  std::array<std::optional<uint64_t>, HELPER_SOURCE_MAX> sourceTasks;

  Impl() = default;
  Impl(const Impl&) = delete;
  Impl& operator=(const Impl&) = delete;
  ~Impl() { closeState(); }

  void closeState() {
    // The plugin's shapes and capture go with it.
    for (OverlayScene*& scene : context.scenes) {
      if (scene != nullptr) {
        scene->dropSlot(context.index);
        scene = nullptr;
      }
    }
    if (scheduler) {
      scheduler->close();
    }
    if (lua != nullptr) {
      Sandbox::close(lua);
      lua = nullptr;
    }
    scheduler.reset();
    context.logField = {};  // its functions are gone
    context.wantedPage.reset();
    context.scheduler = nullptr;
    context.currentTask = nullptr;
  }

  // Turns the plugin off. Its state goes, and with it the memory.
  void fail(std::string i_message, const base::ErrorCode i_code) {
    IV_LOG_WARNING("plugin {} stopped: {}", manifest.name, i_message);
    context.log.add(PLUGIN_LOG_LEVEL_ERROR, i_message);
    error = base::Error{i_code, std::move(i_message)};
    ++context.paintEpoch;
    closeState();
  }

  // A warning of the plugin: in its log, and in the app's log.
  void warn(const std::string_view i_text) {
    IV_LOG_WARNING("plugin {}: {}", manifest.name, i_text);
    context.log.add(PLUGIN_LOG_LEVEL_WARNING, i_text);
  }

  void failScript(std::string i_message) {
    fail(std::move(i_message), base::ERROR_CODE_INVALID_ARGUMENT);
  }

  ScrcpyChannel* scrcpy(const MirrorSlot i_slot) const {
    return context.channels != nullptr ? context.channels->scrcpy.at(i_slot)
                                       : nullptr;
  }

  // Each finger and key that the plugin holds down goes up, on each mirror.
  void release() {
    for (uint8_t each = 0U; each < MIRROR_SLOT_MAX; ++each) {
      PluginContext::HeldInput& held = context.held.at(each);
      if (ScrcpyChannel* const channel = scrcpy(static_cast<MirrorSlot>(each));
          channel != nullptr && channel->ready()) {
        for (const auto& [finger, point] : held.fingersDown) {
          channel->touch(TOUCH_ACTION_UP, point.x, point.y,
                         uint64_t{context.index} * FINGER_COUNT + finger);
        }
        for (const uint32_t code : held.keysDown) {
          channel->key(KEY_ACTION_UP, code);
        }
      }
      held = {};
    }
    LogSourceBindings::removeAll(context);
    StreamBindings::closeAll(context);
    context.sourceHelpers = {};
  }

  // An error of a call: the plugin is off, then what it holds down goes up.
  void failAt(std::string i_message) {
    failScript(std::move(i_message));
    release();
  }

  bool isOn() const { return !error && lua != nullptr; }

  // A page starts to show, if it did not: i_build runs at the first time, then
  // i_onShow, whose name in the log is i_name.
  void showPage(const PageCall& i_build,
                const std::optional<FunctionRef>& i_onShow,
                const std::string_view i_name) {
    PluginContext::PageState& page = context.pageAt(i_build.page);
    if (page.shown) {
      return;
    }
    page.shown = true;
    if (!page.root) {
      page.root = std::make_shared<Component>();
      page.root->node = Column{};
      startPageTask(i_build, "build");
    }
    if (i_onShow && isOn()) {
      startPageTask({.page = i_build.page, .function = *i_onShow}, i_name);
    }
  }

  // The index of a rail page in the registry, by its id.
  std::optional<size_t> pageIndex(const std::string_view i_id) const {
    const auto& pages = context.registry.railPages;
    const auto found = std::ranges::find(pages, i_id, &RailPageSpec::id);
    if (found == pages.end()) {
      return std::nullopt;
    }
    return static_cast<size_t>(found - pages.begin());
  }

  // Runs the maker of a task that is on the stack with its light userdata,
  // then the new task. i_dropped: the warning when too many tasks live.
  void startMade(const std::string_view i_dropped) {
    if (const std::optional<uint64_t> id = made(i_dropped)) {
      runNew(*id);
    }
  }

  // The same, but the new task does not run yet. None if there is no task.
  std::optional<uint64_t> made(const std::string_view i_dropped) {
    if (auto message = Sandbox::call(lua, 1, 1)) {
      failAt(std::move(*message));
      return std::nullopt;
    }
    if (lua_isnil(lua, -1)) {
      lua_pop(lua, 1);
      warn(i_dropped);
      return std::nullopt;
    }
    const auto id = static_cast<uint64_t>(lua_tointeger(lua, -1));
    lua_pop(lua, 1);
    return id;
  }

  // The task of the function of plugin.onStart: it runs in this tick.
  void makeStartTask() {
    int ref = std::exchange(context.startRef, PluginContext::NO_REF);
    lua_pushcfunction(lua, createPlainTask);
    lua_pushlightuserdata(lua, &ref);
    made("too many tasks, plugin.onStart is dropped");
    if (isOn()) {
      luaL_unref(lua, LUA_REGISTRYINDEX, ref);
    }
  }

  // build, onShow or onHide of a page, as a task of the plugin.
  void startPageTask(PageCall i_call, const std::string_view i_what) {
    lua_pushcfunction(lua, createPageTask);
    lua_pushlightuserdata(lua, &i_call);
    startMade(std::format("too many tasks, {} of a page is dropped", i_what));
  }

  // Runs a task that a call made, within the slice of an event.
  std::optional<uint64_t> runNew(const uint64_t i_id) {
    context.budgetEnd = context.clock() + limits.slice;
    if (auto message = scheduler->run(i_id)) {
      failAt(std::move(*message));
      return std::nullopt;
    }
    return scheduler->lives(i_id) ? std::optional<uint64_t>(i_id)
                                  : std::nullopt;
  }

  // The entry point, run once: it registers what the plugin gives.
  void run(const std::filesystem::path& i_folder) {
    std::ifstream stream(i_folder / manifest.entryPoint, std::ios::binary);
    if (!stream) {
      fail(std::format("{} is not in the plugin", manifest.entryPoint),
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
    if (auto message = Sandbox::loadText(lua, text, manifest.entryPoint)) {
      failScript(std::move(*message));
      return;
    }
    if (auto message = Sandbox::call(lua, 0, 0)) {
      failScript(std::move(*message));
      return;
    }
    context.loading = false;
    const auto& sources = context.registry.helperSources;
    for (const HelperSourceSpec& mirror : sources.at(HELPER_SOURCE_MIRROR)) {
      const auto& adb = sources.at(HELPER_SOURCE_ADB);
      if (!mirror.adbSource.empty() &&
          std::ranges::find(adb, mirror.adbSource, &HelperSourceSpec::id) ==
              adb.end()) {
        fail(std::format("registerMirrorSource: the plugin has no ADB source "
                         "\"{}\"",
                         mirror.adbSource),
             base::ERROR_CODE_INVALID_ARGUMENT);
        return;
      }
    }
    const size_t count = context.registry.options.size();
    context.log.add(
        PLUGIN_LOG_LEVEL_INFO,
        std::format("loaded: {} option{}", count, count == 1U ? "" : "s"));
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
  impl->context.index = i_place.index;
  impl->context.scenes = i_place.scenes;
  impl->context.assets = i_place.assets;
  impl->context.channels = i_place.channels;
  impl->context.helpers = i_place.helpers;
  impl->context.optionStore = i_place.options;
  impl->context.storage = i_place.storage;
  impl->context.assetNames = i_manifest.assets;
  impl->context.name = i_manifest.name;
  impl->context.title = i_manifest.title;
  impl->context.files = i_manifest.files;
  impl->context.arguments = i_place.arguments;
  impl->context.folder = i_folder;
  impl->context.taskTime = i_limits.taskTime;
  impl->context.clock =
      i_limits.clock ? i_limits.clock : std::function<TimePoint()>([] {
        return std::chrono::steady_clock::now();
      });
  impl->context.memoryLimit = i_limits.memoryBytes;
  impl->context.hooksPerCall = std::max<int64_t>(
      1, static_cast<int64_t>(i_limits.instructions) / Sandbox::HOOK_STEP);
  impl->run(i_folder);
  return std::unique_ptr<LuaPlugin>(new LuaPlugin(std::move(impl)));
}

std::unique_ptr<LuaPlugin> LuaPlugin::broken(
    const Manifest& i_manifest, const std::filesystem::path& i_folder,
    base::Error i_error) {
  auto impl = std::make_unique<Impl>();
  impl->manifest = i_manifest;
  impl->context.name = i_manifest.name;
  impl->context.folder = i_folder;
  impl->fail(std::move(i_error.message), i_error.code);
  return std::unique_ptr<LuaPlugin>(new LuaPlugin(std::move(impl)));
}

std::unique_ptr<LuaPlugin> LuaPlugin::off(
    const Manifest& i_manifest, const std::filesystem::path& i_folder) {
  auto impl = std::make_unique<Impl>();
  impl->manifest = i_manifest;
  impl->context.name = i_manifest.name;
  impl->context.title = i_manifest.title;
  impl->context.folder = i_folder;
  impl->off = true;
  return std::unique_ptr<LuaPlugin>(new LuaPlugin(std::move(impl)));
}

const Manifest& LuaPlugin::manifest() const { return m_impl->manifest; }

const std::optional<base::Error>& LuaPlugin::error() const {
  return m_impl->error;
}

bool LuaPlugin::isOff() const { return m_impl->off; }

const std::filesystem::path& LuaPlugin::folder() const {
  return m_impl->context.folder;
}

const Registry& LuaPlugin::registry() const { return m_impl->context.registry; }

std::optional<options::OptionValue> LuaPlugin::option(
    const std::string_view i_key) const {
  const PluginContext& context = m_impl->context;
  const options::OptionSpec* const spec =
      OptionBindings::specOf(context, i_key);
  if (spec == nullptr) {
    return std::nullopt;
  }
  return OptionBindings::valueOf(context, *spec);
}

std::expected<void, std::string> LuaPlugin::setOption(
    const std::string_view i_key, const options::OptionValue& i_value) {
  PluginContext& context = m_impl->context;
  const options::OptionSpec* const spec =
      OptionBindings::specOf(context, i_key);
  if (spec == nullptr) {
    return std::unexpected("No such option");
  }
  auto fits = options::OptionRules::check(*spec, i_value);
  if (!fits) {
    return std::unexpected(std::move(fits.error()));
  }
  return OptionBindings::keep(context, *spec, *fits);
}

void LuaPlugin::resetOption(const std::string_view i_key) {
  PluginContext& context = m_impl->context;
  if (const options::OptionSpec* const spec =
          OptionBindings::specOf(context, i_key)) {
    // The default is never kept: keeping it removes the key.
    [[maybe_unused]] const auto removed =
        OptionBindings::keep(context, *spec, spec->fallback);
  }
}

void LuaPlugin::optionChanged(const std::string_view i_key,
                              const options::OptionValue& i_value) {
  Impl& impl = *m_impl;
  if (!impl.isOn() || impl.context.changedRef == PluginContext::NO_REF) {
    return;
  }
  lua_State* const lua = impl.lua;
  ChangedOption changed{i_key, &i_value};
  lua_pushcfunction(lua, createChangedTask);
  lua_pushlightuserdata(lua, &changed);
  if (auto message = Sandbox::call(lua, 1, 1)) {
    impl.failAt(std::move(*message));
    return;
  }
  if (lua_isnil(lua, -1)) {
    lua_pop(lua, 1);
    impl.warn("too many tasks, options.onChanged is dropped");
    return;
  }
  const auto id = static_cast<uint64_t>(lua_tointeger(lua, -1));
  lua_pop(lua, 1);
  impl.runNew(id);
}

const PluginLog& LuaPlugin::log() const { return m_impl->context.log; }

const Component* LuaPlugin::pageTree(const std::string_view i_id) const {
  const auto index = m_impl->pageIndex(i_id);
  return index ? m_impl->context.pages.at(*index).root.get() : nullptr;
}

bool LuaPlugin::isShown(const std::string_view i_id) const {
  const auto index = m_impl->pageIndex(i_id);
  return index && m_impl->context.pages.at(*index).shown;
}

void LuaPlugin::showPage(const std::string_view i_id) {
  Impl& impl = *m_impl;
  const auto index = impl.pageIndex(i_id);
  if (!index || !impl.isOn()) {
    return;
  }
  const RailPageSpec& spec = impl.context.registry.railPages.at(*index);
  impl.showPage({.page = *index, .function = spec.build}, spec.onShow,
                "onShow");
}

std::optional<std::string> LuaPlugin::takeWantedPage() {
  return std::exchange(m_impl->context.wantedPage, std::nullopt);
}

const Component* LuaPlugin::logcatPanelTree() const {
  return m_impl->context.logcatPanel.root.get();
}

void LuaPlugin::openLogcatPanel() {
  Impl& impl = *m_impl;
  if (const auto& spec = impl.context.registry.logcatPanel;
      spec && impl.isOn()) {
    impl.showPage(
        {.page = PluginContext::LOGCAT_PANEL, .function = spec->build},
        spec->onOpen, "onOpen");
  }
}

void LuaPlugin::closeLogcatPanel() {
  m_impl->context.logcatPanel.shown = false;
}

void LuaPlugin::hidePage(const std::string_view i_id) {
  Impl& impl = *m_impl;
  const auto index = impl.pageIndex(i_id);
  if (!index) {
    return;
  }
  PluginContext::PageState& page = impl.context.pages.at(*index);
  if (!page.shown) {
    return;
  }
  page.shown = false;
  const RailPageSpec& spec = impl.context.registry.railPages.at(*index);
  if (spec.onHide && impl.isOn()) {
    impl.startPageTask({.page = *index, .function = *spec.onHide}, "onHide");
  }
}

void LuaPlugin::handle(const ComponentEvent& i_event) {
  Impl& impl = *m_impl;
  if (!impl.isOn() || !i_event.component) {
    return;
  }
  const auto function =
      ComponentKinds::handlerOf(*i_event.component, i_event.kind);
  if (!function) {
    return;
  }
  lua_State* const lua = impl.lua;
  EventCall call{.function = *function, .value = &i_event.value};
  lua_pushcfunction(lua, createEventTask);
  lua_pushlightuserdata(lua, &call);
  impl.startMade("too many tasks, an event of a page is dropped");
}

bool LuaPlugin::hasCard() const {
  return m_impl->context.cardBuildRef != PluginContext::NO_REF;
}

const Component* LuaPlugin::cardTree(const MirrorSlot i_slot) const {
  return m_impl->context.cards.at(i_slot).get();
}

void LuaPlugin::startCard(const MirrorSlot i_slot) {
  Impl& impl = *m_impl;
  if (!impl.isOn() || !hasCard()) {
    return;
  }
  CardStart start{Bindings::newCard(), i_slot};
  impl.context.cards.at(i_slot) = start.root;
  lua_State* const lua = impl.lua;
  lua_pushcfunction(lua, createCardTask);
  lua_pushlightuserdata(lua, &start);
  if (auto message = Sandbox::call(lua, 1, 1)) {
    impl.failAt(std::move(*message));
    return;
  }
  if (lua_isnil(lua, -1)) {
    lua_pop(lua, 1);
    impl.warn("too many tasks, a card is not built");
    return;
  }
  const auto id = static_cast<uint64_t>(lua_tointeger(lua, -1));
  lua_pop(lua, 1);
  impl.runNew(id);
}

void LuaPlugin::stopCard(const MirrorSlot i_slot) {
  Impl& impl = *m_impl;
  if (impl.isOn()) {
    impl.scheduler->cancelOwned(ownerOfCard(i_slot));
  }
  // The mirror is gone: what was down on it is forgotten.
  impl.context.held.at(i_slot) = {};
  impl.context.cards.at(i_slot).reset();
}

std::optional<uint64_t> LuaPlugin::call(
    const FunctionRef& i_function, const CallArgs& i_args,
    const std::optional<MirrorSlot> i_card) {
  Impl& impl = *m_impl;
  if (!impl.isOn()) {
    return std::nullopt;
  }
  lua_State* const lua = impl.lua;
  impl.context.callOwner = i_card ? ownerOfCard(*i_card) : TASK_OWNER_PLUGIN;
  lua_pushcfunction(lua, createTask);
  lua_rawgeti(lua, LUA_REGISTRYINDEX, i_function.id);
  const int32_t count = 1 + pushArgs(lua, i_args);
  auto failure = Sandbox::call(lua, count, 1);
  impl.context.callOwner = TASK_OWNER_PLUGIN;
  if (failure) {
    impl.failAt(std::move(*failure));
    return std::nullopt;
  }
  if (lua_isnil(lua, -1)) {
    lua_pop(lua, 1);
    impl.warn("too many tasks, an event is dropped");
    return std::nullopt;
  }
  const auto id = static_cast<uint64_t>(lua_tointeger(lua, -1));
  lua_pop(lua, 1);
  return impl.runNew(id);
}

bool LuaPlugin::runs(const uint64_t i_task) const {
  const Impl& impl = *m_impl;
  return impl.isOn() && impl.scheduler && impl.scheduler->lives(i_task);
}

void LuaPlugin::cancel(const uint64_t i_task) {
  Impl& impl = *m_impl;
  if (!runs(i_task)) {
    return;
  }
  if (auto error = impl.scheduler->cancel(i_task, impl.lua)) {
    impl.failAt(std::move(*error));
  }
}

void LuaPlugin::connectSource(const HelperSource i_kind,
                              const std::string_view i_id) {
  disconnectSource(i_kind);
  Impl& impl = *m_impl;
  if (!impl.isOn()) {
    return;
  }
  const auto& sources = impl.context.registry.helperSources.at(i_kind);
  const auto found = std::ranges::find(sources, i_id, &HelperSourceSpec::id);
  if (found == sources.end()) {
    return;
  }
  SourceRef source{.kind = i_kind,
                   .index = static_cast<size_t>(found - sources.begin())};
  lua_State* const lua = impl.lua;
  lua_pushcfunction(lua, createConnectTask);
  lua_pushlightuserdata(lua, &source);
  if (auto message = Sandbox::call(lua, 1, 1)) {
    impl.failAt(std::move(*message));
    return;
  }
  if (lua_isnil(lua, -1)) {
    lua_pop(lua, 1);
    impl.warn("too many tasks, the source does not connect");
    return;
  }
  const auto id = static_cast<uint64_t>(lua_tointeger(lua, -1));
  lua_pop(lua, 1);
  impl.sourceTasks.at(i_kind) = impl.runNew(id);
}

void LuaPlugin::disconnectSource(const HelperSource i_kind) {
  Impl& impl = *m_impl;
  if (const auto task =
          std::exchange(impl.sourceTasks.at(i_kind), std::nullopt)) {
    cancel(*task);
  }
  auto& helpers = impl.context.sourceHelpers;
  const auto helper = std::exchange(helpers.at(i_kind), nullptr);
  // One that serves another source goes on.
  if (helper && std::ranges::find(helpers, helper) == helpers.end()) {
    StreamBindings::logHelperErrors(impl.context);
    helper->close();
  }
}

bool LuaPlugin::servesSource(const HelperSource i_kind) const {
  const auto& helper = m_impl->context.sourceHelpers.at(i_kind);
  return helper && helper->phase() != STREAM_PHASE_ENDED;
}

bool LuaPlugin::adbConnected() const {
  const Impl& impl = *m_impl;
  const ProcessHelpers* const port = impl.context.helpers != nullptr
                                         ? impl.context.helpers->processes
                                         : nullptr;
  return port != nullptr && servesSource(HELPER_SOURCE_ADB) &&
         port->adbConnected(*impl.context.sourceHelpers.at(HELPER_SOURCE_ADB));
}

bool LuaPlugin::connectsSource(const HelperSource i_kind) const {
  const Impl& impl = *m_impl;
  const auto& task = impl.sourceTasks.at(i_kind);
  return impl.isOn() && task && impl.scheduler->lives(*task);
}

bool LuaPlugin::finishExec(const ExecDone& i_done) {
  Impl& impl = *m_impl;
  return impl.scheduler && impl.scheduler->deliverExec(i_done);
}

bool LuaPlugin::finishScan(LogScanDone& o_done) {
  Impl& impl = *m_impl;
  return impl.scheduler && impl.scheduler->deliverScan(o_done);
}

bool LuaPlugin::logSourceClosed(const LogSourceClosed& i_closed) {
  Impl& impl = *m_impl;
  auto& sources = impl.context.logSources;
  const auto found = sources.find(i_closed.source);
  if (found == sources.end()) {
    return false;
  }
  if (impl.isOn() && found->second.closed != PluginContext::NO_REF) {
    LogSourceClosed closed = i_closed;
    lua_pushcfunction(impl.lua, createClosedTask);
    lua_pushlightuserdata(impl.lua, &closed);
    impl.startMade("too many tasks, onClosed of a log source is dropped");
  }
  // Not found->second: onClosed may have removed the source.
  if (impl.isOn() && i_closed.end != LOG_SOURCE_END_REPLACED) {
    LogSourceBindings::forget(impl.lua, i_closed.source);
  }
  return true;
}

bool LuaPlugin::startLogSave(const LogSaveStart& i_start) {
  Impl& impl = *m_impl;
  const auto& sources = impl.context.logSources;
  const auto found = sources.find(i_start.source);
  if (!impl.isOn() || found == sources.end() ||
      found->second.save == PluginContext::NO_REF) {
    return false;
  }
  LogSaveStart start = i_start;
  lua_pushcfunction(impl.lua, createSaveTask);
  lua_pushlightuserdata(impl.lua, &start);
  const std::optional<uint64_t> id =
      impl.made("too many tasks, onSave of a log source is dropped");
  if (!id) {
    return false;
  }
  impl.runNew(*id);
  return true;
}

void LuaPlugin::editLogField(const LogFieldText& i_field) {
  Impl& impl = *m_impl;
  const std::optional<LogFieldListener>& listener =
      impl.context.registry.logFieldListener;
  if (!impl.isOn() || !listener) {
    return;
  }
  PluginContext::LogField& field = impl.context.logField;
  const bool isSame = field.text && field.text->slot == i_field.slot;
  if (!isSame) {
    leaveLogField();
  }
  if (!impl.isOn() || !listener->slots.at(i_field.slot)) {
    return;
  }
  if (const auto task = std::exchange(field.editTask, std::nullopt)) {
    cancel(*task);  // its <close> variables may turn the plugin off
    if (!impl.isOn()) {
      return;
    }
  }
  field.text = i_field;
  ++field.revision;
  field.isHeld = false;
  field.edit.reset();
  lua_pushcfunction(impl.lua, LogFieldBindings::createEdit);
  lua_pushnil(impl.lua);
  // The id first: holdApply looks for it while the task runs.
  field.editTask = impl.made("too many tasks, onEdit of a field is dropped");
  if (const std::optional<uint64_t> task = field.editTask) {
    impl.runNew(*task);
  }
}

void LuaPlugin::leaveLogField() {
  Impl& impl = *m_impl;
  PluginContext::LogField& field = impl.context.logField;
  if (!impl.isOn() || !field.text) {
    return;
  }
  field.text.reset();
  ++field.revision;
  field.isHeld = false;
  field.edit.reset();
  LogFieldBindings::dropRows(impl.lua, field.rows);
  if (const auto task = std::exchange(field.editTask, std::nullopt)) {
    cancel(*task);
  }
}

const LogFieldRows& LuaPlugin::logFieldRows() const {
  return m_impl->context.logField.rows;
}

bool LuaPlugin::holdsLogField() const {
  return m_impl->context.logField.isHeld;
}

void LuaPlugin::pickLogField(const size_t i_group, const size_t i_row) {
  Impl& impl = *m_impl;
  const PluginContext::LogField& field = impl.context.logField;
  if (!impl.isOn() || !field.text || i_group >= field.rows.groups.size() ||
      i_row >= field.rows.groups[i_group].rows.size()) {
    return;
  }
  std::optional<FunctionRef> picked =
      field.rows.groups[i_group].rows[i_row].onPicked;
  if (!picked) {
    return;
  }
  lua_pushcfunction(impl.lua, LogFieldBindings::createPick);
  lua_pushlightuserdata(impl.lua, &*picked);
  impl.startMade("too many tasks, onPicked of a row is dropped");
}

std::optional<LogFieldEdit> LuaPlugin::takeLogFieldEdit() {
  return std::exchange(m_impl->context.logField.edit, std::nullopt);
}

void LuaPlugin::paintLine(const LogContext& i_context, const uint64_t i_version,
                          const LogLineView& i_line, const LogPanel i_panel,
                          std::vector<LogPaint>& o_paints) {
  Impl& impl = *m_impl;
  if (!impl.isOn() || !impl.context.registry.logPainter) {
    return;
  }
  const size_t before = o_paints.size();
  if (auto message = LogPaintBindings::paintLine(impl.lua, i_context, i_version,
                                                 i_line, i_panel, o_paints)) {
    o_paints.resize(before);
    impl.failAt(std::move(*message));
  }
}

void LuaPlugin::paintQuery(const LogContext& i_context,
                           const uint64_t i_version,
                           std::vector<LogPaint>& o_paints) {
  Impl& impl = *m_impl;
  if (!impl.isOn() || !impl.context.registry.logQueryPainter ||
      !i_context.search) {
    return;
  }
  const size_t before = o_paints.size();
  if (auto message = LogPaintBindings::paintQuery(impl.lua, i_context,
                                                  i_version, o_paints)) {
    o_paints.resize(before);
    impl.failAt(std::move(*message));
  }
}

uint64_t LuaPlugin::paintEpoch() const { return m_impl->context.paintEpoch; }

void LuaPlugin::drawCustom(const Custom& i_custom, CustomCanvas& o_canvas,
                           const MirrorSlot i_card) {
  Impl& impl = *m_impl;
  if (!impl.isOn()) {
    return;
  }
  lua_State* const lua = impl.lua;
  impl.context.canvas = &o_canvas;
  impl.context.callOwner = ownerOfCard(i_card);
  lua_rawgeti(lua, LUA_REGISTRYINDEX, i_custom.draw.id);
  Bindings::pushUi(lua);
  auto message = Sandbox::call(lua, 1, 0);
  impl.context.canvas = nullptr;
  impl.context.callOwner = TASK_OWNER_PLUGIN;
  if (message) {
    impl.failAt(std::move(*message));
  }
}

void LuaPlugin::releaseCustom(const Custom& i_custom, const MirrorSlot i_card) {
  Impl& impl = *m_impl;
  if (!impl.isOn() || !i_custom.releaseAll) {
    return;
  }
  lua_State* const lua = impl.lua;
  impl.context.callOwner = ownerOfCard(i_card);
  lua_rawgeti(lua, LUA_REGISTRYINDEX, i_custom.releaseAll->id);
  auto message = Sandbox::call(lua, 0, 0);
  impl.context.callOwner = TASK_OWNER_PLUGIN;
  if (message) {
    impl.failAt(std::move(*message));
  }
}

bool LuaPlugin::listensConfig() const {
  return m_impl->isOn() && m_impl->context.configRef != PluginContext::NO_REF;
}

bool LuaPlugin::needsConfigText() const {
  return listensConfig() && !m_impl->context.configSeen;
}

void LuaPlugin::seeConfig(const std::string_view i_text) {
  if (needsConfigText()) {
    m_impl->context.configSeen = std::string(i_text);
  }
}

void LuaPlugin::configChanged(const std::string_view i_text) {
  Impl& impl = *m_impl;
  if (!listensConfig()) {
    return;
  }
  std::optional<std::string>& seen = impl.context.configSeen;
  const bool isNew = seen && *seen != i_text;
  seen = std::string(i_text);
  if (isNew) {
    int ref = impl.context.configRef;
    lua_pushcfunction(impl.lua, createPlainTask);
    lua_pushlightuserdata(impl.lua, &ref);
    impl.startMade("too many tasks, config.onChanged is dropped");
  }
}

bool LuaPlugin::finishApply(const ApplyDone& i_done) {
  Impl& impl = *m_impl;
  if (i_done.plugin != impl.manifest.name) {
    return false;
  }
  // The plugin's own change is not news to it. A change that it has not seen,
  // from before, still is.
  if (i_done.error.empty() && impl.context.configSeen == i_done.before) {
    impl.context.configSeen = i_done.after;
  }
  if (impl.scheduler) {
    impl.scheduler->deliverApply(i_done);
  }
  return true;
}

void LuaPlugin::tick(const TimePoint i_budgetEnd) {
  Impl& impl = *m_impl;
  if (!impl.isOn()) {
    return;
  }
  if (impl.context.startRef != PluginContext::NO_REF) {
    impl.makeStartTask();
    if (!impl.isOn()) {
      return;
    }
  }
  if (auto message = impl.scheduler->tick(i_budgetEnd)) {
    impl.failAt(std::move(*message));
    return;
  }
  StreamBindings::logHelperErrors(impl.context);
}

std::optional<TimePoint> LuaPlugin::nextWake() const {
  const Impl& impl = *m_impl;
  if (!impl.isOn()) {
    return std::nullopt;
  }
  if (impl.context.startRef != PluginContext::NO_REF) {
    return impl.context.clock();
  }
  return impl.scheduler->nextWake();
}

void LuaPlugin::stop() {
  Impl& impl = *m_impl;
  if (impl.isOn()) {
    impl.scheduler->cancelAll();
  }
  impl.release();
}

void LuaPlugin::watch(const MirrorSlot i_slot, const PointerEvent& i_event) {
  Impl& impl = *m_impl;
  if (i_slot >= MIRROR_SLOT_MAX || !impl.isOn()) {
    return;
  }
  const int ref = impl.context.overlayRefs.at(i_slot).input;
  if (ref == PluginContext::NO_REF) {
    return;
  }
  lua_State* const lua = impl.lua;
  // The table of the event is made in the protected call.
  lua_pushcfunction(lua, callWatch);
  lua_rawgeti(lua, LUA_REGISTRYINDEX, ref);
  lua_pushlightuserdata(lua, const_cast<PointerEvent*>(&i_event));
  if (auto message = Sandbox::call(lua, 2, 0)) {
    impl.failAt(std::move(*message));
  }
}

void LuaPlugin::resized(const MirrorSlot i_slot, const ScreenInfo& i_display) {
  Impl& impl = *m_impl;
  if (i_slot >= MIRROR_SLOT_MAX || !impl.isOn()) {
    return;
  }
  const int ref = impl.context.overlayRefs.at(i_slot).resize;
  if (ref == PluginContext::NO_REF) {
    return;
  }
  lua_State* const lua = impl.lua;
  lua_pushcfunction(lua, createTask);
  lua_rawgeti(lua, LUA_REGISTRYINDEX, ref);
  lua_pushinteger(lua, i_display.width);
  lua_pushinteger(lua, i_display.height);
  if (auto message = Sandbox::call(lua, 3, 1)) {
    impl.failScript(std::move(*message));
    return;
  }
  if (lua_isnil(lua, -1)) {
    impl.warn(std::format("too many tasks, {}.onResize is dropped",
                          Bindings::overlayNameOf(i_slot)));
  }
  lua_pop(lua, 1);
}

uint64_t LuaPlugin::memoryUsed() const { return m_impl->context.memoryUsed; }

size_t LuaPlugin::taskCount() const {
  const Impl& impl = *m_impl;
  return impl.scheduler ? impl.scheduler->liveCount() : 0U;
}

}  // namespace iv::plugin
