#include "iv/adbdevicejobs/JobPush.h"

#include <utility>

namespace iv::adbdevicejobs {

PushStatus JobPush::status() const {
  const std::lock_guard lock(m_mutex);
  return m_status;
}

std::string JobPush::message() const {
  const std::lock_guard lock(m_mutex);
  return m_message;
}

bool JobPush::end(const PushStatus i_status, std::string i_message) {
  const std::lock_guard lock(m_mutex);
  if (m_status != PUSH_STATUS_RUNNING || i_status == PUSH_STATUS_RUNNING) {
    return false;
  }
  m_status = i_status;
  m_message = std::move(i_message);
  return true;
}

}  // namespace iv::adbdevicejobs
