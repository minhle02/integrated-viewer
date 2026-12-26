#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "iv/kvstorage/Store.h"
#include "iv/plugin/core/DeviceChannels.h"
#include "iv/plugin/host/PluginHost.h"
#include "iv/plugin/ui/ExtensionPanel.h"
#include "iv/plugin/ui/OverlayPainter.h"
#include "iv/scrcpy/app/MirrorState.h"
#include "iv/scrcpy/ui/Overlay.h"

namespace iv::scrcpy {

// The plugins over the picture of one mirror: the panel that draws their cards
// of this mirror, and, on the first mirror, the overlay where they draw and
// take the mouse. Each mirror of the integrated apps has one. The window ticks
// the plugins: this object does not.
class PanelOverlay final : public Overlay {
 public:
  // The host of the window's plugins must outlive this object. i_redrawWithin
  // asks the window for a frame within so many milliseconds, for a task that a
  // handler of the panel started. i_painter draws the overlay; none: Dear
  // ImGui. o_settings keeps the panel's mode, its plugins and whether it is
  // open, in i_section (see PanelSettings), and must outlive this object;
  // none: they are not kept. The app reads whether the panel is open into the
  // MirrorState that it starts with; this object writes each change of it.
  PanelOverlay(plugin::PluginHost& o_host, plugin::MirrorSlot i_slot,
               kvstorage::Store* o_settings, std::string_view i_section,
               std::function<void(uint32_t)> i_redrawWithin = {},
               std::unique_ptr<plugin::OverlayPainter> i_painter = nullptr);

  // The state that a mirror starts with: i_start, with the panel open if
  // i_section of i_settings says that it was open. No store: closed.
  static MirrorState startState(const kvstorage::Store* i_settings,
                                std::string_view i_section,
                                MirrorState i_start = {});

  // Draws the panel when it is open. Keeps whether it is open when that
  // changes.
  void draw(const Rect& i_bounds, const OverlayFrame& i_frame,
            const ui::Look& i_look) override;
  void paint(const Rect& i_picture, const std::optional<ScreenPoint>& i_mouse,
             const ui::Look& i_look) override;
  bool pointer(const OverlayPointer& i_event) override;
  bool escape() override;
  bool hasOverlay() const override;
  std::optional<std::string> statusNote() const override;

 private:
  // A point of the screen in display pixels, held in the display.
  plugin::PointerEvent toDisplay(const ScreenPoint& i_at,
                                 const Rect& i_picture) const;

  // This mirror has the overlay.
  bool hasScene() const;

  plugin::PluginHost& m_host;
  plugin::MirrorSlot m_slot;
  plugin::ExtensionPanel m_panel;
  std::function<void(uint32_t)> m_redrawWithin;
  std::unique_ptr<plugin::OverlayPainter> m_painter;
  // The display of the last frame.
  plugin::ScreenInfo m_display;
  kvstorage::Store* m_settings;
  std::string m_section;
  // Whether the panel was open in the last frame. None before the first.
  std::optional<bool> m_open;
};

}  // namespace iv::scrcpy
