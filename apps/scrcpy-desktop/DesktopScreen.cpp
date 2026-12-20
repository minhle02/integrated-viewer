#include "DesktopScreen.h"

namespace iv::scrcpy {

DesktopScreen::DesktopScreen(platform::PictureSlot& o_slot,
                             const ui::Window& i_window)
    : m_slot(o_slot), m_texture(i_window) {}

void DesktopScreen::draw(const Rect& i_rect, const bool i_dimmed) {
  if (m_slot.take(m_picture)) {
    m_texture.update(m_picture.width, m_picture.height, m_picture.y,
                     m_picture.u, m_picture.v);
  }
  m_texture.draw({i_rect.x, i_rect.y, i_rect.width, i_rect.height}, i_dimmed);
}

void DesktopScreen::hide() {
  // A picture that came while none showed is taken, so that the next one shown
  // is not an old one.
  if (m_slot.take(m_picture)) {
    m_texture.update(m_picture.width, m_picture.height, m_picture.y,
                     m_picture.u, m_picture.v);
  }
}

}  // namespace iv::scrcpy
