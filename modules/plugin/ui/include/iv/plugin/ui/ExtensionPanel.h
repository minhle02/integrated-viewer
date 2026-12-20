#pragma once

#include <memory>

#include "iv/plugin/core/Geometry.h"
#include "iv/plugin/core/PluginDevice.h"
#include "iv/plugin/host/PluginHost.h"
#include "iv/ui/Look.h"

namespace iv::plugin {

// The floating window over the picture that holds the cards of the plugins. It
// draws the cards, takes the mouse, and runs the actions of the parts that the
// user presses. Called on the UI thread, in the frame. Needs a Dear ImGui
// context.
//
// The panel holds at most one pressed part, and lets it go when the mouse
// button goes up, when it is not enabled, when the window loses the focus, when
// the plugins reload, and when the plugins change under it.
class ExtensionPanel {
 public:
  // Both must outlive this object.
  ExtensionPanel(PluginHost& o_host, PluginDevice& o_device);
  ExtensionPanel(const ExtensionPanel&) = delete;
  ExtensionPanel& operator=(const ExtensionPanel&) = delete;
  ~ExtensionPanel();

  // Draws the window, kept inside i_bounds (the area of the picture), as the
  // last window of the frame. i_enabled: a mirror runs. Not enabled: the cards
  // are grey, they take no input, and a part that is held is let go.
  void draw(const Rect& i_bounds, bool i_enabled, const ui::Look& i_look);

  // Lets go of the part that is held, as if the mouse button went up.
  void releaseAll();

  // Where the window is, as it was drawn last.
  Rect windowRect() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> m_impl;
};

}  // namespace iv::plugin
