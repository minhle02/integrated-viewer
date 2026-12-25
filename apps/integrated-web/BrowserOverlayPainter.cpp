#include "BrowserOverlayPainter.h"

#include "iv/platform/BrowserOverlay.h"

namespace iv::scrcpy {

void BrowserOverlayPainter::paint(const plugin::ScreenFrame& i_frame,
                                  const plugin::OverlayScene& i_scene,
                                  const ui::Look& i_look) {
  if (m_video == nullptr) {
    return;
  }
  const size_t next = 1U - m_sent;
  plugin::OverlayCommands& list = m_lists.at(next);
  list.begin(i_frame.picture);
  plugin::paintOverlay(list, i_frame, i_scene, i_look);
  if (m_anySent && list == m_lists.at(m_sent)) {
    return;
  }
  platform::BrowserOverlay::draw(*m_video, list.numbers(), list.texts());
  m_sent = next;
  m_anySent = true;
}

}  // namespace iv::scrcpy
