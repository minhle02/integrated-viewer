#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>

#include "iv/base/Error.h"
#include "iv/plugin/core/Action.h"
#include "iv/plugin/core/Component.h"
#include "iv/plugin/core/CustomCanvas.h"
#include "iv/plugin/core/Manifest.h"
#include "iv/plugin/core/PluginDevice.h"

namespace iv::plugin {

struct Limits {
  // The memory that the plugin's Lua state may hold, in bytes.
  uint64_t memoryBytes = uint64_t{8} << 20U;
  // The Lua instructions of one call. A load is one call.
  uint32_t instructions = 1000000U;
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
                                         const Limits& i_limits);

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

  // Runs a function action. An error turns the plugin off. Nothing runs if it
  // is off.
  void call(const FunctionRef& i_function, PluginDevice& o_device,
            const CallArgs& i_args);
  // Gives the answer of a dev.exec to the callback that waits for it. False if
  // the ticket is not one of this plugin. An error in the callback turns the
  // plugin off.
  bool finishExec(const ExecDone& i_done, PluginDevice& o_device);
  // The draw function of a Custom area, once for a frame.
  void drawCustom(const Custom& i_custom, CustomCanvas& o_canvas,
                  PluginDevice& o_device);
  // The release_all function of a Custom area, if it has one.
  void releaseCustom(const Custom& i_custom, PluginDevice& o_device);

  // The bytes that the Lua state holds now.
  uint64_t memoryUsed() const;

 private:
  struct Impl;
  explicit LuaPlugin(std::unique_ptr<Impl> i_impl);

  std::unique_ptr<Impl> m_impl;
};

}  // namespace iv::plugin
