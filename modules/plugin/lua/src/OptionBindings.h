#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>

#include "iv/options/OptionSpec.h"

struct lua_State;

namespace iv::plugin {

struct PluginContext;

// The options of a plugin: plugin.registerOption and the global options.
class OptionBindings {
 public:
  // The most options that a plugin may register.
  static constexpr size_t MOST_OPTIONS = 200U;

  // Adds registerOption to the plugin table at i_plugin, and sets the global
  // options. Called in a protected call.
  static void install(lua_State* o_lua, int32_t i_plugin);

  // The registered spec of the key, or null.
  static const options::OptionSpec* specOf(const PluginContext& i_context,
                                           std::string_view i_key);

  // The kept value of the option if it fits the spec, or the default.
  static options::OptionValue valueOf(const PluginContext& i_context,
                                      const options::OptionSpec& i_spec);

  // Keeps a value that fits the spec. The default removes the key: the store
  // keeps only the values that are not at their default. The reason if the
  // store could not keep it.
  static std::expected<void, std::string> keep(
      PluginContext& o_context, const options::OptionSpec& i_spec,
      const options::OptionValue& i_value);

  // Pushes the value: a boolean, an integer, a number or a string.
  static void pushValue(lua_State* o_lua, const options::OptionValue& i_value);
};

}  // namespace iv::plugin
