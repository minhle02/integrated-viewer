#include "iv/platform/PictureSlot.h"

#include <utility>

namespace iv::platform {

void PictureSlot::put(Picture& o_picture) {
  const std::lock_guard lock(m_mutex);
  std::swap(m_picture, o_picture);
  m_isNew = true;
}

bool PictureSlot::take(Picture& o_picture) {
  const std::lock_guard lock(m_mutex);
  if (!m_isNew) {
    return false;
  }
  std::swap(m_picture, o_picture);
  m_isNew = false;
  return true;
}

}  // namespace iv::platform
