#include "iv/logcat/app/filters/FiltersUpdate.h"

#include <algorithm>
#include <optional>
#include <span>
#include <utility>
#include <variant>
#include <vector>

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

void on(const QuickEdited& i_msg, FiltersState& o_state, Outs&) {
  edited(o_state);
  o_state.quick.pid = i_msg.pid;
  o_state.quick.tid = i_msg.tid;
  o_state.quick.tag = i_msg.tag;
  o_state.quick.message = i_msg.message;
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

void on(const FiltersReplied& i_msg, FiltersState& o_state, Outs&) {
  auto* const applying = std::get_if<FiltersApplying>(&o_state.phase);
  if (applying == nullptr) {
    return;
  }
  if (i_msg.error) {
    o_state.phase = FiltersRejected{*i_msg.error};
  } else {
    o_state.applied = std::move(applying->sent);
    o_state.phase = FiltersEditing{};
  }
}

}  // namespace

mvu::Step<FiltersState, FiltersOut> FiltersUpdate::apply(
    FiltersState i_state, const FiltersMsg& i_msg) {
  Outs out;
  std::visit([&i_state, &out](const auto& i_one) { on(i_one, i_state, out); },
             i_msg);
  // Color filters take effect at once, so they are checked at once.
  i_state.colorError = colorErrorOf(i_state);
  return {std::move(i_state), std::move(out)};
}

}  // namespace iv::logcat
