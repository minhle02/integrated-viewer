#include "InputManager.h"

#include <utility>

#include "iv/logcat/api/RequestCheck.h"

namespace iv::logcat {

InputManager::InputManager(Looper& i_looper) : m_looper(i_looper) {}

std::expected<void, RequestError> InputManager::post(Request i_request) {
  if (auto checked = RequestCheck::check(i_request); !checked) {
    return checked;
  }
  m_looper.post(std::move(i_request));
  return {};
}

}  // namespace iv::logcat
