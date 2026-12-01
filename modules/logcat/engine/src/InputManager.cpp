#include "iv/logcat/engine/InputManager.h"

#include <span>
#include <utility>
#include <variant>

#include "iv/logcat/core/FilterEvaluator.h"
#include "iv/logcat/core/TextMatcher.h"

namespace iv::logcat {
namespace {

// Rows are copies of the text, so one fetch must not ask for the whole log.
constexpr uint32_t MAX_FETCH_COUNT = 10000U;

bool isFetchCount(const uint32_t i_count) {
  return i_count > 0U && i_count <= MAX_FETCH_COUNT;
}

}  // namespace

InputManager::InputManager(Looper& i_looper) : m_looper(i_looper) {}

std::expected<void, RequestError> InputManager::post(Request i_request) {
  if (const auto* const open = std::get_if<OpenFiles>(&i_request);
      open != nullptr && open->paths.empty()) {
    return std::unexpected(RequestError{
        std::nullopt, {base::ERROR_CODE_INVALID_ARGUMENT, "no files to open"}});
  }
  const auto* const rows = std::get_if<FetchRows>(&i_request);
  const auto* const results = std::get_if<FetchResults>(&i_request);
  if ((rows != nullptr && !isFetchCount(rows->count)) ||
      (results != nullptr && !isFetchCount(results->count))) {
    return std::unexpected(RequestError{
        std::nullopt,
        {base::ERROR_CODE_INVALID_ARGUMENT, "a fetch is 1 to 10000 rows"}});
  }
  if (const auto* const search = std::get_if<StartSearch>(&i_request)) {
    if (search->pattern.pattern.empty()) {
      return std::unexpected(RequestError{
          std::nullopt,
          {base::ERROR_CODE_INVALID_ARGUMENT, "nothing to search for"}});
    }
    // Compiled here only to find what is wrong.
    auto compiled = TextMatcher::create(std::span(&search->pattern, 1U));
    if (!compiled) {
      return std::unexpected(
          RequestError{std::nullopt, std::move(compiled.error().error)});
    }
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
    if (filter.enabled && when.levels == 0U && !when.pid && !when.tid &&
        !when.tag && !when.message) {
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
