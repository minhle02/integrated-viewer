#include "iv/logcat/engine/InputManager.h"

#include <utility>
#include <variant>

namespace iv::logcat {
namespace {

// Rows are copies of the text, so one fetch must not ask for the whole log.
constexpr uint32_t MAX_FETCH_COUNT = 10000U;

}  // namespace

InputManager::InputManager(Looper& i_looper) : m_looper(i_looper) {}

std::expected<void, base::Error> InputManager::post(Request i_request) {
  if (const auto* const open = std::get_if<OpenFiles>(&i_request);
      open != nullptr && open->paths.empty()) {
    return std::unexpected(
        base::Error{base::ERROR_CODE_INVALID_ARGUMENT, "no files to open"});
  }
  if (const auto* const fetch = std::get_if<FetchRows>(&i_request);
      fetch != nullptr &&
      (fetch->count == 0U || fetch->count > MAX_FETCH_COUNT)) {
    return std::unexpected(base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                                       "a fetch is 1 to 10000 rows"});
  }
  m_looper.post(std::move(i_request));
  return {};
}

}  // namespace iv::logcat
