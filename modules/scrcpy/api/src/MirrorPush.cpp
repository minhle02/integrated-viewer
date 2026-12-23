#include "iv/scrcpy/api/MirrorPush.h"

#include <utility>

namespace iv::scrcpy {

PushStatus MirrorPush::status() const {
  const std::lock_guard lock(m_mutex);
  return m_status;
}

std::string MirrorPush::message() const {
  const std::lock_guard lock(m_mutex);
  return m_message;
}

bool MirrorPush::end(const PushStatus i_status, std::string i_message) {
  const std::lock_guard lock(m_mutex);
  if (m_status != PUSH_STATUS_RUNNING || i_status == PUSH_STATUS_RUNNING) {
    return false;
  }
  m_status = i_status;
  m_message = std::move(i_message);
  return true;
}

}  // namespace iv::scrcpy
