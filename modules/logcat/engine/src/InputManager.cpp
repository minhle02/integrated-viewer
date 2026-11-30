#include "iv/logcat/engine/InputManager.h"

#include <utility>
#include <variant>

#include "iv/logcat/core/FilterEvaluator.h"

namespace iv::logcat {
namespace {

// Rows are copies of the text, so one fetch must not ask for the whole log.
constexpr uint32_t MAX_FETCH_COUNT = 10000U;

}  // namespace

InputManager::InputManager(Looper& i_looper) : m_looper(i_looper) {}

std::expected<void, RequestError> InputManager::post(Request i_request) {
  if (const auto* const open = std::get_if<OpenFiles>(&i_request);
      open != nullptr && open->paths.empty()) {
    return std::unexpected(RequestError{
        std::nullopt, {base::ERROR_CODE_INVALID_ARGUMENT, "no files to open"}});
  }
  if (const auto* const fetch = std::get_if<FetchRows>(&i_request);
      fetch != nullptr &&
      (fetch->count == 0U || fetch->count > MAX_FETCH_COUNT)) {
    return std::unexpected(RequestError{
        std::nullopt,
        {base::ERROR_CODE_INVALID_ARGUMENT, "a fetch is 1 to 10000 rows"}});
  }
  if (const auto* const set = std::get_if<SetFilters>(&i_request)) {
    if (auto checked = check(set->filters); !checked) {
      return checked;
    }
  }
  m_looper.post(std::move(i_request));
  return {};
}

std::expected<void, RequestError> InputManager::check(
    const FilterSet& i_filters) {
  for (const Filter& filter : i_filters.filters) {
    const Predicate& when = filter.when;
    if (filter.enabled && when.levels == 0U && when.pids.empty() &&
        when.tids.empty() && !when.tag && !when.message) {
      return std::unexpected(RequestError{
          filter.id, {base::ERROR_CODE_INVALID_ARGUMENT, "has no condition"}});
    }
  }
  // Compiled here only to find what is wrong, so that a bad set never reaches
  // the load that is running.
  auto compiled = FilterEvaluator::create(i_filters);
  if (!compiled) {
    return std::unexpected(RequestError{compiled.error().filterId,
                                        std::move(compiled.error().error)});
  }
  return {};
}

}  // namespace iv::logcat
