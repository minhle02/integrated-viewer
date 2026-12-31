#pragma once

#include <cstdint>
#include <optional>

#include "iv/plugin/core/ConfigAccess.h"

struct lua_State;

namespace iv::plugin {

// The configuration of the app and the storage of a plugin: plugin.onStart,
// dialog.pickFile, config and storage.
class ConfigBindings {
 public:
  // Adds onStart to the plugin table at i_plugin, and sets the globals dialog,
  // config and storage. Called in a protected call.
  static void install(lua_State* o_lua, int32_t i_plugin);

  // The answer of config.apply: true and the parts that were not read, or nil
  // and the error. Gives the count of values.
  static int32_t pushApply(lua_State* o_lua,
                           const std::optional<ApplyDone>& i_done);
};

}  // namespace iv::plugin
