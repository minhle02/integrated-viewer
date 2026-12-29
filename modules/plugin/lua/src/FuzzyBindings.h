#pragma once

struct lua_State;

namespace iv::plugin {

// `fuzzy`: the matcher of names that the app uses for its own lists.
class FuzzyBindings {
 public:
  // Adds the global. Called in a protected call.
  static void install(lua_State* o_lua);
};

}  // namespace iv::plugin
