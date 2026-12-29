#pragma once

#include <cstddef>
#include <cstdint>

#include "iv/plugin/core/Component.h"

struct lua_State;

namespace iv::plugin {

// The components of the pages: the constructors of the flow kinds, the
// methods of all components, and plugin.registerRailPage and
// plugin.registerLogcatPanel with their pages.
class ComponentBindings {
 public:
  // The most rail pages of a plugin.
  static constexpr size_t MOST_PAGES = 16U;
  // The most components in the tree of one page.
  static constexpr size_t MOST_PAGE_COMPONENTS = 5000U;

  // Makes the weak table of the components' userdata, and the metatable of
  // pages. Called in a protected call, before the others.
  static void install(lua_State* o_lua);
  // Adds the methods of the components to the table at i_methods: the
  // __index of their metatable.
  static void addMethods(lua_State* o_lua, int32_t i_methods);
  // Adds the constructors of the flow kinds to the `ui` table at i_ui.
  static void addConstructors(lua_State* o_lua, int32_t i_ui);
  // Adds registerRailPage and registerLogcatPanel to the plugin table at
  // i_plugin.
  static void addRegister(lua_State* o_lua, int32_t i_plugin);

  // Pushes the page of the rail page at i_page, as build, onShow and onHide
  // get it. Its tree must be there. Called in a protected call.
  static void pushPage(lua_State* o_lua, size_t i_page);

  // Pushes the value of an event: nothing for none. Gives the count.
  static int32_t pushValue(lua_State* o_lua, const ComponentValue& i_value);
};

}  // namespace iv::plugin
