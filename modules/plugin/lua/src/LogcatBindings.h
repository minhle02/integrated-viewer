#pragma once

#include <cstdint>
#include <optional>

#include "iv/plugin/core/LogAccess.h"

struct lua_State;

namespace iv::plugin {

// `logcat`: the scans and the quick filter.
class LogcatBindings {
 public:
  // Adds the global. Called in a protected call.
  static void install(lua_State* o_lua);

  // Pushes what the scan of a task gave: its table, or nil, the reason and the
  // message. Gives the count of values. i_done must live until it returns.
  static int32_t pushScan(lua_State* o_lua,
                          const std::optional<LogScanDone>& i_done);
};

}  // namespace iv::plugin
