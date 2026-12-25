#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "iv/kvstorage/Store.h"
#include "iv/mvu/Dispatch.h"
#include "iv/plugin/host/PluginHost.h"
#include "iv/plugin/ui/ExtensionPanel.h"
#include "iv/plugin/ui/OverlayPainter.h"
#include "iv/scrcpy/app/ExecInbox.h"
#include "iv/scrcpy/app/MirrorMsg.h"
#include "iv/scrcpy/app/MirrorPluginDevice.h"
#include "iv/scrcpy/app/MirrorState.h"
#include "iv/scrcpy/ui/Overlay.h"

namespace iv::scrcpy {

// The plugins over the picture: the plugins that the folders hold, their device
// (the mirror, as messages), the panel that draws them, and the overlay where
// they draw and take the mouse. Each mirror of the integrated apps has one.
class PanelOverlay final : public Overlay {
 public:
  // The folders are in the order of PluginHost: a later one replaces a plugin
  // of an earlier one that has the same id. The dispatcher and the inbox, where
  // the answers of commands come, must outlive this object. i_redrawWithin asks
  // the window for a frame within so many milliseconds, for a task that waits
  // for a time. i_painter draws the overlay; none: Dear ImGui. i_assets gives
  // the declared files of the plugins; none: their folders. o_settings keeps
  // the panel's mode, its plugins and whether it is open, in i_section (see
  // PanelSettings), and must outlive this object; none: they are not kept. The
  // app reads whether the panel is open into the MirrorState that it starts
  // with; this object writes each change of it.
  PanelOverlay(std::vector<std::filesystem::path> i_folders,
               mvu::Dispatch<MirrorMsg> i_dispatch, ExecInbox& o_inbox,
               kvstorage::Store* o_settings, std::string_view i_section,
               std::function<void(uint32_t)> i_redrawWithin = {},
               std::unique_ptr<plugin::OverlayPainter> i_painter = nullptr,
               std::unique_ptr<plugin::AssetSource> i_assets = nullptr);

  // The state that a mirror starts with: i_start, with the panel open if
  // i_section of i_settings says that it was open. No store: closed.
  static MirrorState startState(const kvstorage::Store* i_settings,
                                std::string_view i_section,
                                MirrorState i_start = {});

  // Runs the tasks of the plugins in each frame, and draws the panel when it
  // is open. Keeps whether it is open when that changes.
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

  plugin::PluginHost m_host;
  MirrorPluginDevice m_device;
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
