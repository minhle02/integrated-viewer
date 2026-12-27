#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "iv/plugin/core/LogPaint.h"

struct lua_State;

namespace iv::plugin {

struct PluginContext;

// plugin.registerLogcatPainter, registerLogcatQueryPainter and repaintLogcat,
// and the values that the painters get.
class LogPaintBindings {
 public:
  // The most paints that a painter may give for one row.
  static constexpr size_t MOST_PAINTS = 64U;

  // Adds the calls to the plugin table at i_plugin. Called in a protected
  // call.
  static void install(lua_State* o_lua, int32_t i_plugin);

  // Runs the painter of rows, and appends its paints. The error, if any.
  static std::optional<std::string> paintLine(lua_State* o_lua,
                                              const LogContext& i_context,
                                              uint64_t i_version,
                                              const LogLineView& i_line,
                                              LogPanel i_panel,
                                              std::vector<LogPaint>& o_paints);

  // The same for the painter of the query, when there is an active search.
  static std::optional<std::string> paintQuery(lua_State* o_lua,
                                               const LogContext& i_context,
                                               uint64_t i_version,
                                               std::vector<LogPaint>& o_paints);
};

}  // namespace iv::plugin
