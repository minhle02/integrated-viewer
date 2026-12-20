#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "PluginContext.h"

struct lua_State;

namespace iv::plugin {

// The Lua state of a plugin, and what keeps the plugin in it.
class Sandbox {
 public:
  // The count hook runs after this many instructions.
  static constexpr int32_t HOOK_STEP = 1000;

  // A state that has the safe libraries only, an allocator with the context's
  // limit, a count hook, `print`, and a `require` of the plugin's own folder.
  // None if there is no memory for it.
  static lua_State* open(PluginContext& o_context);

  static void close(lua_State* o_lua);

  static PluginContext& contextOf(lua_State* i_lua);

  // Loads text as a chunk of Lua source and leaves it on the stack. Compiled
  // chunks are refused. Gives the error, if any.
  static std::optional<std::string> loadText(lua_State* o_lua,
                                             std::string_view i_text,
                                             const std::string& i_chunkName);

  // Calls the function under the i_args arguments on the stack, in protected
  // mode, with the instruction budget of one call. The results are left on the
  // stack. Gives the error, with a traceback, if any.
  static std::optional<std::string> call(lua_State* o_lua, int32_t i_args,
                                         int32_t i_results);
};

}  // namespace iv::plugin
