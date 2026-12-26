#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string_view>

#include "iv/plugin/core/DeviceChannels.h"
#include "iv/plugin/core/Geometry.h"
#include "iv/plugin/core/PanelChoice.h"
#include "iv/plugin/host/PluginHost.h"
#include "iv/ui/Look.h"

namespace iv::plugin {

// The floating window over the picture of one mirror that holds the cards of
// the plugins for that mirror. It
// draws the cards, takes the mouse, and runs the actions of the parts that the
// user presses. Called on the UI thread, in the frame. Needs a Dear ImGui
// context.
//
// The panel holds at most one pressed part, and lets it go when the mouse
// button goes up, when it is not enabled, when the window loses the focus, when
// the plugins reload, when the plugins change under it, when a card starts or
// stops with its mirror, and when the user
// changes the mode or the plugin that Single shows.
//
// Two buttons in the title bar set the mode. Grid puts the cards in columns,
// as many as the width holds. Single shows the card of one plugin, chosen in a
// drop-down, at most PANEL_SINGLE_MAX_WIDTH wide.
class ExtensionPanel {
 public:
  using ChoiceChanged = std::function<void(const PanelChoice&)>;

  // The host must outlive this object. i_slot: the mirror of the panel. Its
  // cards show, and the keys of short forms go to its scrcpyChannel.
  // i_choice: the mode and the plugin at first. i_onChoice is called, in the
  // frame, each time that the user changes them.
  ExtensionPanel(PluginHost& o_host, MirrorSlot i_slot,
                 PanelChoice i_choice = {}, ChoiceChanged i_onChoice = {});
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

  // Where the card of the plugin is, as it was drawn last, also if it was
  // scrolled out of sight. None if it was not drawn: Single shows another.
  std::optional<Rect> cardRect(std::string_view i_id) const;

  // The mode and the plugin, as the user chose them last.
  const PanelChoice& choice() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> m_impl;
};

}  // namespace iv::plugin
