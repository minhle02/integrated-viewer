#include "iv/logcat/app/filters/FiltersUpdate.h"

#include <algorithm>
#include <optional>
#include <span>
#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/app/RecentList.h"
#include "iv/logcat/app/filters/FilterChanges.h"
#include "iv/logcat/app/filters/FilterLayers.h"
#include "iv/logcat/core/FilterMarker.h"

namespace iv::logcat {
namespace {

using Outs = std::vector<FiltersOut>;
using Items = std::vector<FilterItem>;

Items::iterator find(FiltersState& o_state, const FilterId i_id) {
  return std::ranges::find_if(o_state.items, [i_id](const FilterItem& i_item) {
    return i_item.filter.id == i_id;
  });
}

// A change by the user puts a refusal behind them.
void edited(FiltersState& o_state) {
  if (std::holds_alternative<FiltersRejected>(o_state.phase)) {
    o_state.phase = FiltersEditing{};
  }
}

bool isApplying(const FiltersState& i_state) {
  return std::holds_alternative<FiltersApplying>(i_state.phase);
}

// Sends one layer of i_set. Only the engine's own part of the set changes when
// it takes it: the rest stays as the engine has it.
void submit(FilterSet i_set, const Layer i_layer, FiltersState& o_state,
            Outs& o_out) {
  o_out.emplace_back(
      FiltersSubmitted{i_layer, i_layer == LAYER_FILTERS
                                    ? FilterLayers::filtersLayer(i_set)
                                    : FilterLayers::quickLayer(i_set.quick)});
  o_state.phase = FiltersApplying{std::move(i_set), i_layer};
}

// The first color filter that is on and does not compile.
std::optional<RequestError> colorErrorOf(const FiltersState& i_state) {
  for (const FilterItem& item : i_state.items) {
    if (!item.filter.enabled || item.filter.kind != FILTER_KIND_COLOR) {
      continue;
    }
    auto marker = FilterMarker::create(std::span(&item.filter, 1U));
    if (!marker) {
      return RequestError{item.filter.id, std::move(marker.error().error)};
    }
  }
  return std::nullopt;
}

// Whether two lists hold the same filters, in the same order.
bool sameItems(const Items& i_left, const Items& i_right) {
  return std::ranges::equal(
      i_left, i_right, [](const FilterItem& i_a, const FilterItem& i_b) {
        return i_a.filter.id == i_b.filter.id &&
               i_a.filter.kind == i_b.filter.kind &&
               i_a.filter.enabled == i_b.filter.enabled &&
               FilterChanges::samePredicate(i_a.filter.when, i_b.filter.when) &&
               i_a.name == i_b.name && i_a.color == i_b.color &&
               i_a.style == i_b.style;
      });
}

// One function for each message. A message without one stops the build.

void on(const FilterAdded& i_msg, FiltersState& o_state, Outs&) {
  edited(o_state);
  FilterItem item = i_msg.item;
  item.filter.id = ++o_state.lastId;
  o_state.items.push_back(std::move(item));
}

void on(const FilterChanged& i_msg, FiltersState& o_state, Outs&) {
  const auto item = find(o_state, i_msg.item.filter.id);
  if (item != o_state.items.end()) {
    edited(o_state);
    *item = i_msg.item;
  }
}

void on(const FilterRemoved& i_msg, FiltersState& o_state, Outs&) {
  const auto item = find(o_state, i_msg.id);
  if (item != o_state.items.end()) {
    edited(o_state);
    o_state.items.erase(item);
  }
}

void on(const FilterMoved& i_msg, FiltersState& o_state, Outs&) {
  const auto item = find(o_state, i_msg.id);
  if (item == o_state.items.end()) {
    return;
  }
  if (i_msg.step == FILTER_STEP_UP && item != o_state.items.begin()) {
    std::iter_swap(item, item - 1);
  } else if (i_msg.step == FILTER_STEP_DOWN &&
             item + 1 != o_state.items.end()) {
    std::iter_swap(item, item + 1);
  }
}

void on(const FilterToggled& i_msg, FiltersState& o_state, Outs&) {
  const auto item = find(o_state, i_msg.id);
  if (item != o_state.items.end()) {
    edited(o_state);
    item->filter.enabled = i_msg.enabled;
  }
}

void on(const FiltersAllToggled& i_msg, FiltersState& o_state, Outs&) {
  edited(o_state);
  for (FilterItem& item : o_state.items) {
    item.filter.enabled = i_msg.enabled;
  }
}

std::optional<TextMatch>& quickText(Predicate& o_quick,
                                    const QuickField i_field) {
  switch (i_field) {
    case QUICK_FIELD_PID:
      return o_quick.pid;
    case QUICK_FIELD_TID:
      return o_quick.tid;
    case QUICK_FIELD_TAG:
      return o_quick.tag;
    default:
      return o_quick.message;
  }
}

// Keeps whether a field matches case, and tells the parent when that changed.
void keepCase(const QuickField i_field, const bool i_matchCase,
              FiltersState& o_state, Outs& o_out) {
  if (o_state.quickMatchCase[i_field] != i_matchCase) {
    o_state.quickMatchCase[i_field] = i_matchCase;
    o_out.emplace_back(QuickCaseChanged{});
  }
}

void on(const QuickEdited& i_msg, FiltersState& o_state, Outs& o_out) {
  edited(o_state);
  o_state.quick.pid = i_msg.pid;
  o_state.quick.tid = i_msg.tid;
  o_state.quick.tag = i_msg.tag;
  o_state.quick.message = i_msg.message;
  for (uint8_t index = 0U; index < QUICK_FIELD_MAX; ++index) {
    const auto field = static_cast<QuickField>(index);
    if (const std::optional<TextMatch>& text =
            quickText(o_state.quick, field)) {
      keepCase(field, !text->ignoreCase, o_state, o_out);
    }
  }
}

// The quick filter goes to the engine alone: what has been changed in the list
// and not applied stays that way.
void submitQuick(FiltersState& o_state, Outs& o_out) {
  FilterSet set = o_state.applied;
  set.quick = o_state.quick;
  submit(std::move(set), LAYER_QUICK, o_state, o_out);
}

void on(const QuickApplyPressed&, FiltersState& o_state, Outs& o_out) {
  if (!isApplying(o_state) && FilterChanges::quickNeedsReading(o_state)) {
    submitQuick(o_state, o_out);
  }
}

void on(const QuickCaseSet& i_msg, FiltersState& o_state, Outs& o_out) {
  if (i_msg.field >= QUICK_FIELD_MAX) {
    return;
  }
  keepCase(i_msg.field, i_msg.matchCase, o_state, o_out);
  std::optional<TextMatch>& text = quickText(o_state.quick, i_msg.field);
  if (text) {
    edited(o_state);
    text->ignoreCase = !i_msg.matchCase;
    on(QuickApplyPressed{}, o_state, o_out);
  }
}

QuickFieldMask bit(const QuickField i_field) {
  return static_cast<QuickFieldMask>(1U << i_field);
}

// The text that the engine has for a quick field.
const std::optional<TextMatch>& appliedText(const FiltersState& i_state,
                                            const QuickField i_field) {
  const Predicate& quick = i_state.applied.quick;
  switch (i_field) {
    case QUICK_FIELD_PID:
      return quick.pid;
    case QUICK_FIELD_TID:
      return quick.tid;
    case QUICK_FIELD_TAG:
      return quick.tag;
    default:
      return quick.message;
  }
}

// Puts what the engine has for a quick field at the top of its recent list.
void record(const QuickField i_field, FiltersState& o_state, Outs& o_out) {
  const std::optional<TextMatch>& text = appliedText(o_state, i_field);
  if (o_state.keepsRecent && text &&
      RecentList::pushed(o_state.recent[i_field], text->pattern)) {
    o_out.emplace_back(QuickRecentChanged{i_field});
  }
}

void recordCommitted(FiltersState& o_state, Outs& o_out) {
  const QuickFieldMask committing =
      std::exchange(o_state.committing, QuickFieldMask{0U});
  for (uint8_t field = 0U; field < QUICK_FIELD_MAX; ++field) {
    if ((committing & bit(static_cast<QuickField>(field))) != 0U) {
      record(static_cast<QuickField>(field), o_state, o_out);
    }
  }
}

// The user left a field: the quick filter applies if the engine does not have
// it, and the field is recorded when the engine has taken it.
void on(const QuickCommitted& i_msg, FiltersState& o_state, Outs& o_out) {
  if (isApplying(o_state)) {
    o_state.committing |= bit(i_msg.field);
  } else if (FilterChanges::quickNeedsReading(o_state)) {
    o_state.committing |= bit(i_msg.field);
    submitQuick(o_state, o_out);
  } else if (!std::holds_alternative<FiltersRejected>(o_state.phase)) {
    record(i_msg.field, o_state, o_out);
  }
}

void on(const QuickCleared&, FiltersState& o_state, Outs& o_out) {
  if (isApplying(o_state)) {
    return;
  }
  edited(o_state);
  o_state.quick = Predicate{};
  if (FilterChanges::quickNeedsReading(o_state)) {
    submitQuick(o_state, o_out);
  }
}

// As if the user typed each field and left it: while the list applies, the
// quick filter waits for its reply.
void on(const QuickSet& i_msg, FiltersState& o_state, Outs& o_out) {
  edited(o_state);
  o_state.quick = i_msg.quick;
  o_state.quick.line.reset();
  o_state.committing =
      static_cast<QuickFieldMask>((1U << QUICK_FIELD_MAX) - 1U);
  if (!isApplying(o_state)) {
    if (FilterChanges::quickNeedsReading(o_state)) {
      submitQuick(o_state, o_out);
    } else {
      recordCommitted(o_state, o_out);
    }
  }
}

// Only the levels go to the engine: what has been typed and not applied stays
// that way too.
void on(const LevelToggled& i_msg, FiltersState& o_state, Outs& o_out) {
  if (isApplying(o_state) || i_msg.level == LOG_LEVEL_UNKNOWN ||
      i_msg.level >= LOG_LEVEL_MAX) {
    return;
  }
  o_state.quick.levels =
      static_cast<LevelMask>(o_state.quick.levels ^ (1U << i_msg.level));
  FilterSet set = o_state.applied;
  set.quick.levels = o_state.quick.levels;
  submit(std::move(set), LAYER_QUICK, o_state, o_out);
}

// The list goes alone: the quick filter is applied by itself.
void on(const FiltersApplyPressed&, FiltersState& o_state, Outs& o_out) {
  if (!isApplying(o_state) && FilterChanges::listNeedsReading(o_state)) {
    FilterSet set = o_state.applied;
    set.filters = FilterChanges::setOf(o_state).filters;
    submit(std::move(set), LAYER_FILTERS, o_state, o_out);
  }
}

void on(const FiltersReplied& i_msg, FiltersState& o_state, Outs& o_out) {
  auto* const applying = std::get_if<FiltersApplying>(&o_state.phase);
  if (applying == nullptr) {
    return;
  }
  if (i_msg.error) {
    o_state.phase = FiltersRejected{*i_msg.error};
    o_state.committing = 0U;
    return;
  }
  const Layer layer = applying->layer;
  o_state.applied = std::move(applying->sent);
  o_state.phase = FiltersEditing{};
  // The user may have left a field while the list applied: then the quick
  // filter goes now, and the field is recorded with its reply.
  if (layer != LAYER_QUICK && o_state.committing != 0U &&
      FilterChanges::quickNeedsReading(o_state)) {
    submitQuick(o_state, o_out);
  } else {
    recordCommitted(o_state, o_out);
  }
}

}  // namespace

mvu::Step<FiltersState, FiltersOut> FiltersUpdate::apply(
    FiltersState i_state, const FiltersMsg& i_msg) {
  Outs out;
  const Items before = i_state.items;
  std::visit([&i_state, &out](const auto& i_one) { on(i_one, i_state, out); },
             i_msg);
  if (!sameItems(before, i_state.items)) {
    out.emplace_back(FilterListChanged{});
  }
  // Color filters take effect at once, so they are checked at once.
  i_state.colorError = colorErrorOf(i_state);
  return {std::move(i_state), std::move(out)};
}

}  // namespace iv::logcat
