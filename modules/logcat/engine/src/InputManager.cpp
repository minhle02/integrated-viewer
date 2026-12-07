#include "InputManager.h"

#include <optional>
#include <utility>
#include <variant>

#include "iv/logcat/core/FilterEvaluator.h"

namespace iv::logcat {
namespace {

// Rows are copies of the text, so one fetch must not ask for the whole log.
constexpr uint32_t MAX_FETCH_COUNT = 10000U;

bool isFetchCount(const uint32_t i_count) {
  return i_count > 0U && i_count <= MAX_FETCH_COUNT;
}

// Spans in row order, none over another, with a fetch's worth of rows at most.
bool areCopySpans(const std::vector<RowSpan>& i_spans) {
  uint64_t rows = 0U;
  uint64_t end = 0U;
  for (const RowSpan& span : i_spans) {
    if (span.count == 0U || span.count > MAX_FETCH_COUNT || span.first < end) {
      return false;
    }
    end = span.first + span.count;
    rows += span.count;
  }
  return rows > 0U && rows <= MAX_FETCH_COUNT;
}

}  // namespace

InputManager::InputManager(Looper& i_looper) : m_looper(i_looper) {}

std::expected<void, RequestError> InputManager::post(Request i_request) {
  if (const auto* const open = std::get_if<OpenFiles>(&i_request);
      open != nullptr && open->paths.empty()) {
    return std::unexpected(RequestError{
        std::nullopt, {base::ERROR_CODE_INVALID_ARGUMENT, "no files to open"}});
  }
  if (const auto* const rows = std::get_if<FetchRows>(&i_request)) {
    if (!isFetchCount(rows->count)) {
      return std::unexpected(RequestError{
          std::nullopt,
          {base::ERROR_CODE_INVALID_ARGUMENT, "a fetch is 1 to 10000 rows"}});
    }
    if (rows->panel >= PANEL_MAX) {
      return std::unexpected(RequestError{
          std::nullopt, {base::ERROR_CODE_INVALID_ARGUMENT, "no such panel"}});
    }
  }
  if (const auto* const copy = std::get_if<FetchCopy>(&i_request)) {
    if (!areCopySpans(copy->spans)) {
      return std::unexpected(
          RequestError{std::nullopt,
                       {base::ERROR_CODE_INVALID_ARGUMENT,
                        "a copy is 1 to 10000 rows, in order"}});
    }
    if (copy->from >= PANEL_MAX) {
      return std::unexpected(RequestError{
          std::nullopt, {base::ERROR_CODE_INVALID_ARGUMENT, "no such panel"}});
    }
  }
  if (const auto* const stream = std::get_if<StartStream>(&i_request);
      stream != nullptr && stream->serial.empty()) {
    return std::unexpected(RequestError{
        std::nullopt,
        {base::ERROR_CODE_INVALID_ARGUMENT, "no device to stream from"}});
  }
  if (const auto* const set = std::get_if<SetLayer>(&i_request)) {
    if (auto checked = check(*set); !checked) {
      return checked;
    }
  }
  m_looper.post(std::move(i_request));
  return {};
}

std::expected<void, RequestError> InputManager::check(const SetLayer& i_set) {
  if (i_set.layer >= LAYER_MAX || i_set.extent >= LAYER_EXTENT_MAX) {
    return std::unexpected(RequestError{
        std::nullopt, {base::ERROR_CODE_INVALID_ARGUMENT, "no such layer"}});
  }
  // Only the filters of the list are named: the other layers hold one filter
  // that the user does not know by its id.
  const auto fault = [&i_set](const FilterId i_id) {
    return i_set.layer == LAYER_FILTERS ? std::optional<FilterId>(i_id)
                                        : std::nullopt;
  };
  for (const Filter& filter : i_set.filters) {
    if (filter.kind == FILTER_KIND_COLOR) {
      return std::unexpected(
          RequestError{fault(filter.id),
                       {base::ERROR_CODE_INVALID_ARGUMENT,
                        "a color filter is for the app, not for the engine"}});
    }
    const Predicate& when = filter.when;
    if (filter.enabled && when.levels == 0U && !when.pid && !when.tid &&
        !when.tag && !when.message && !when.line) {
      return std::unexpected(RequestError{
          fault(filter.id),
          {base::ERROR_CODE_INVALID_ARGUMENT, "has no condition"}});
    }
    if (filter.enabled && when.line && when.line->pattern.empty()) {
      return std::unexpected(RequestError{
          fault(filter.id),
          {base::ERROR_CODE_INVALID_ARGUMENT, "nothing to search for"}});
    }
  }
  // Compiled here only to find what is wrong, so that a bad layer never reaches
  // the load that is running.
  auto compiled = FilterEvaluator::create(i_set.filters);
  if (!compiled) {
    return std::unexpected(RequestError{
        i_set.layer == LAYER_FILTERS ? compiled.error().filterId : std::nullopt,
        std::move(compiled.error().error)});
  }
  return {};
}

}  // namespace iv::logcat
