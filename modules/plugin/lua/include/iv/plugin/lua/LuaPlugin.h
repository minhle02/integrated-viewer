#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>

#include "iv/base/Error.h"
#include "iv/plugin/core/Action.h"
#include "iv/plugin/core/Asset.h"
#include "iv/plugin/core/Component.h"
#include "iv/plugin/core/CustomCanvas.h"
#include "iv/plugin/core/Manifest.h"
#include "iv/plugin/core/OverlayScene.h"
#include "iv/plugin/core/PluginDevice.h"

namespace iv::plugin {

using TimePoint = std::chrono::steady_clock::time_point;

struct Limits {
  // The memory that the plugin's Lua state may hold, in bytes.
  uint64_t memoryBytes = uint64_t{8} << 20U;
  // The Lua instructions of one call that is not a task. A load is one call.
  uint32_t instructions = 1000000U;
  // The tasks that may live at once.
  uint32_t tasks = 64U;
  // The Lua time of a task with no wait of its own.
  std::chrono::milliseconds taskTime{5000};
  // The time of one run of a handler that starts at an event, before it waits
  // for the next frame.
  std::chrono::milliseconds slice{4};
  // The clock of the tasks. Empty: the steady clock.
  std::function<TimePoint()> clock;
};

// Where a plugin is in its host: its slot, which sets its fingers on the device
// and its shapes on the overlay. The scene must outlive the plugin.
struct PluginPlace {
  uint32_t slot = 0U;
  OverlayScene* scene = nullptr;  // none: no overlay
  // Where its declared files come from. It must outlive the plugin. None:
  // each one is not found.
  AssetSource* assets = nullptr;
};

// One plugin: its Lua state, the tree that its script built, or its error. Used
// on the UI thread only.
//
// A plugin that fails is off: it keeps its error, and its Lua state is gone, so
// no function of it runs again. Its tree stays as data, for the parts that
// are held to be released by their short forms.
class LuaPlugin {
 public:
  // Reads the manifest's entry file in i_folder and runs it. Never fails: a
  // plugin that does not load has its error.
  static std::unique_ptr<LuaPlugin> load(const Manifest& i_manifest,
                                         const std::filesystem::path& i_folder,
                                         const Limits& i_limits,
                                         const PluginPlace& i_place = {});

  // A plugin that could not even start, as its manifest is wrong: only its
  // error.
  static std::unique_ptr<LuaPlugin> broken(const Manifest& i_manifest,
                                           base::Error i_error);

  LuaPlugin(const LuaPlugin&) = delete;
  LuaPlugin& operator=(const LuaPlugin&) = delete;
  ~LuaPlugin();

  const Manifest& manifest() const;
  // Set: the plugin is off. The first line is the message, with its file and
  // line. The rest, if any, is the traceback.
  const std::optional<base::Error>& error() const;
  // A column that holds what panel.add was given, in order.
  const Component& root() const;

  // Runs a function action as a new task: at once, until it ends or waits. An
  // error turns the plugin off. Nothing runs if it is off. Gives the id of the
  // task if it has not ended: it waits, or yielded at the end of its time.
  std::optional<uint64_t> call(const FunctionRef& i_function,
                               PluginDevice& o_device, const CallArgs& i_args);
  // The task of a call has not ended yet.
  bool runs(uint64_t i_task) const;
  // Ends the task of a call that waits, as t:cancel() does: its <close>
  // variables run. An error in one turns the plugin off.
  void cancel(uint64_t i_task, PluginDevice& o_device);
  // Gives the answer of a dev.exec to the callback (API 1) or the task that
  // waits for it. False if the ticket is not one of this plugin. An error in
  // the callback turns the plugin off. A task gets it at the next tick.
  bool finishExec(const ExecDone& i_done, PluginDevice& o_device);
  // Once each frame: continues the tasks whose wait is over, until i_budgetEnd.
  // With no mirror, the fingers and keys that are down are forgotten: the
  // device is gone.
  void tick(PluginDevice& o_device, TimePoint i_budgetEnd,
            const TickInput& i_input);
  // When a task needs the next tick: now if one is ready, the end of the
  // nearest sleep, or none.
  std::optional<TimePoint> nextWake() const;
  // Ends all tasks, as t:cancel() does, before the plugin goes. Then each
  // finger and key that the plugin holds down goes up.
  void stop(PluginDevice& o_device);
  // An event of the mouse that goes to the device: overlay.onInput sees it,
  // as a call that is not a task. An error turns the plugin off.
  void watch(const PointerEvent& i_event, PluginDevice& o_device);
  // The display changed: overlay.onResize(w, h) starts as a task.
  void resized(const ScreenInfo& i_display);
  // The draw function of a Custom area, once for a frame.
  void drawCustom(const Custom& i_custom, CustomCanvas& o_canvas,
                  PluginDevice& o_device);
  // The release_all function of a Custom area, if it has one.
  void releaseCustom(const Custom& i_custom, PluginDevice& o_device);

  // The bytes that the Lua state holds now.
  uint64_t memoryUsed() const;
  // The tasks that live now.
  size_t taskCount() const;

 private:
  struct Impl;
  explicit LuaPlugin(std::unique_ptr<Impl> i_impl);

  std::unique_ptr<Impl> m_impl;
};

}  // namespace iv::plugin
