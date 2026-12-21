#pragma once

#include <filesystem>
#include <vector>

#include "iv/mvu/Dispatch.h"
#include "iv/plugin/host/PluginHost.h"
#include "iv/plugin/ui/ExtensionPanel.h"
#include "iv/scrcpy/app/ExecInbox.h"
#include "iv/scrcpy/app/MirrorMsg.h"
#include "iv/scrcpy/app/MirrorPluginDevice.h"
#include "iv/scrcpy/ui/Overlay.h"

namespace iv::scrcpy {

// The window of the plugins over the picture: the plugins that the folders
// hold, their device (the mirror, as messages), and the panel that draws them.
// The scrcpy apps share it.
class PanelOverlay final : public Overlay {
 public:
  // The folders are in the order of PluginHost: a later one replaces a plugin
  // of an earlier one that has the same id. The dispatcher and the inbox, where
  // the answers of commands come, must outlive this object.
  PanelOverlay(std::vector<std::filesystem::path> i_folders,
               mvu::Dispatch<MirrorMsg> i_dispatch, ExecInbox& o_inbox);

  void draw(const Rect& i_bounds, bool i_enabled,
            const ui::Look& i_look) override;

 private:
  plugin::PluginHost m_host;
  MirrorPluginDevice m_device;
  plugin::ExtensionPanel m_panel;
};

}  // namespace iv::scrcpy
