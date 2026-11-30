#include "iv/logcat/engine/InputManager.h"

#include <utility>
#include <variant>

namespace iv::logcat {

InputManager::InputManager(Looper& i_looper) : m_looper(i_looper) {}

std::expected<void, base::Error> InputManager::post(Request i_request) {
  if (const auto* const open = std::get_if<OpenFiles>(&i_request);
      open != nullptr && open->paths.empty()) {
    return std::unexpected(
        base::Error{base::ERROR_CODE_INVALID_ARGUMENT, "no files to open"});
  }
  if (const auto* const fetch = std::get_if<FetchRows>(&i_request);
      fetch != nullptr && fetch->count == 0U) {
    return std::unexpected(
        base::Error{base::ERROR_CODE_INVALID_ARGUMENT, "no rows asked for"});
  }
  m_looper.post(std::move(i_request));
  return {};
}

}  // namespace iv::logcat
