#pragma once

#include <string_view>

#include "iv/plugin/lua/LuaPlugin.h"
#include "iv/plugin/ui/ComponentPainter.h"
#include "iv/ui/Look.h"

namespace iv::plugin {

// A rail page of a plugin, in the current Dear ImGui area: its title, and its
// tree, which scrolls. The handlers of what the user did run after the paint,
// as tasks of the plugin. A plugin that failed shows its error; a page that is
// gone, a note.
class RailPageView {
 public:
  // i_plugin: null if it is gone.
  static void draw(LuaPlugin* o_plugin, std::string_view i_id,
                   const ui::Look& i_look, ComponentPainterMemory& o_memory);
};

}  // namespace iv::plugin
