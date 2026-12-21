#include "PanelOverlay.h"

#include <utility>

namespace iv::scrcpy {

PanelOverlay::PanelOverlay(std::vector<std::filesystem::path> i_folders,
                           mvu::Dispatch<MirrorMsg> i_dispatch,
                           ExecInbox& o_inbox)
    : m_host(std::move(i_folders)),
      m_device(std::move(i_dispatch), o_inbox),
      m_panel(m_host, m_device) {}

void PanelOverlay::draw(const Rect& i_bounds, const bool i_enabled,
                        const ui::Look& i_look) {
  m_panel.draw(
      plugin::Rect{i_bounds.x, i_bounds.y, i_bounds.width, i_bounds.height},
      i_enabled, i_look);
}

}  // namespace iv::scrcpy
