#include "iv/logcat/app/filters/FiltersUpdate.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "iv/base/UniqueName.h"
#include "iv/logcat/app/RecentList.h"
#include "iv/logcat/app/filters/FilterChanges.h"
#include "iv/logcat/app/filters/FilterLayers.h"
#include "iv/logcat/app/filters/FilterSets.h"
#include "iv/logcat/core/FilterMarker.h"

namespace iv::logcat {
namespace {

using Outs = std::vector<FiltersOut>;
using Sets = std::vector<NamedFilters>;

constexpr std::string_view NEW_SET_NAME = "New set";
constexpr std::string_view IMPORTED_SET_NAME = "Imported set";

// Where a filter is.
struct Place {
  NamedFilters* set = nullptr;
  std::vector<FilterItem>::iterator item;
};

std::optional<Place> find(FiltersState& o_state, const FilterId i_id) {
  for (NamedFilters& set : o_state.sets) {
    const auto item = std::ranges::find_if(
        set.items,
        [i_id](const FilterItem& i_item) { return i_item.filter.id == i_id; });
    if (item != set.items.end()) {
      return Place{&set, item};
    }
  }
  return std::nullopt;
}

Sets::iterator findSet(FiltersState& o_state, const SetId i_id) {
  return std::ranges::find(o_state.sets, i_id, &NamedFilters::id);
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
  for (const FilterItem& item : i_state.active) {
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

// An ID that no set has.
SetId freeId(FiltersState& o_state, const Sets& i_sets) {
  SetId id = o_state.nextSetId;
  while (id == 0U || FilterSets::find(o_state.sets, id) != nullptr ||
         FilterSets::find(i_sets, id) != nullptr) {
    ++id;
  }
  o_state.nextSetId = id + 1U;
  return id;
}

int64_t largestOrder(const Sets& i_sets) {
  int64_t largest = 0;
  for (const NamedFilters& set : i_sets) {
    largest = std::max(largest, set.order);
  }
  return largest;
}

// Gives the filters of a set that comes in their IDs here.
void number(FiltersState& o_state, NamedFilters& o_set) {
  for (FilterItem& item : o_set.items) {
    item.filter.id = ++o_state.lastId;
  }
}

// Whether two sets are the same, the IDs of the filters and of the set aside.
bool sameContent(const NamedFilters& i_left, const NamedFilters& i_right) {
  return i_left.name == i_right.name && i_left.on == i_right.on &&
         std::ranges::equal(i_left.items, i_right.items,
                            [](const FilterItem& i_a, const FilterItem& i_b) {
                              FilterItem b = i_b;
                              b.filter.id = i_a.filter.id;
                              return i_a == b;
                            });
}

// One function for each message. A message without one stops the build.

void on(const FilterAdded& i_msg, FiltersState& o_state, Outs&) {
  auto set = findSet(o_state, i_msg.set);
  if (set == o_state.sets.end()) {
    if (i_msg.set != 0U) {
      return;
    }
    set = o_state.sets.begin();
  }
  if (set == o_state.sets.end() ||
      FilterSets::count(o_state.sets) >= FilterSets::MOST_FILTERS) {
    return;
  }
  edited(o_state);
  FilterItem item = i_msg.item;
  item.filter.id = ++o_state.lastId;
  set->items.push_back(std::move(item));
}

void on(const FilterChanged& i_msg, FiltersState& o_state, Outs&) {
  const auto place = find(o_state, i_msg.item.filter.id);
  if (!place) {
    return;
  }
  edited(o_state);
  const auto to = findSet(o_state, i_msg.set);
  if (to == o_state.sets.end() || &*to == place->set) {
    *place->item = i_msg.item;
    return;
  }
  place->set->items.erase(place->item);
  to->items.push_back(i_msg.item);
}

void on(const FilterRemoved& i_msg, FiltersState& o_state, Outs&) {
  if (const auto place = find(o_state, i_msg.id)) {
    edited(o_state);
    place->set->items.erase(place->item);
  }
}

// A filter stays in its set.
void on(const FilterMoved& i_msg, FiltersState& o_state, Outs&) {
  const auto place = find(o_state, i_msg.id);
  if (!place) {
    return;
  }
  const auto item = place->item;
  if (i_msg.step == FILTER_STEP_UP && item != place->set->items.begin()) {
    std::iter_swap(item, item - 1);
  } else if (i_msg.step == FILTER_STEP_DOWN &&
             item + 1 != place->set->items.end()) {
    std::iter_swap(item, item + 1);
  }
}

void on(const FilterToggled& i_msg, FiltersState& o_state, Outs&) {
  if (const auto place = find(o_state, i_msg.id)) {
    edited(o_state);
    place->item->filter.enabled = i_msg.enabled;
  }
}

void on(const FiltersAllToggled& i_msg, FiltersState& o_state, Outs&) {
  edited(o_state);
  for (NamedFilters& set : o_state.sets) {
    for (FilterItem& item : set.items) {
      item.filter.enabled = i_msg.enabled;
    }
  }
}

void on(const SetsAllToggled& i_msg, FiltersState& o_state, Outs&) {
  edited(o_state);
  for (NamedFilters& set : o_state.sets) {
    set.on = i_msg.on;
  }
}

void on(const SetAdded& i_msg, FiltersState& o_state, Outs&) {
  edited(o_state);
  std::string name = base::UniqueName::tidy(i_msg.name);
  if (name.empty()) {
    name = NEW_SET_NAME;
  }
  NamedFilters set{
      .id = freeId(o_state, {}),
      .name = base::UniqueName::free(name, FilterSets::names(o_state.sets)),
      .on = true,
      .order = largestOrder(o_state.sets) + 1,
      .items = {}};
  o_state.sets.push_back(std::move(set));
}

void on(const SetRenamed& i_msg, FiltersState& o_state, Outs&) {
  const auto set = findSet(o_state, i_msg.id);
  const std::string name = base::UniqueName::tidy(i_msg.name);
  if (set == o_state.sets.end() || name.empty()) {
    return;
  }
  std::vector<std::string> others = FilterSets::names(o_state.sets);
  others.erase(others.begin() + (set - o_state.sets.begin()));
  set->name = base::UniqueName::free(name, others);
}

void on(const SetToggled& i_msg, FiltersState& o_state, Outs&) {
  if (const auto set = findSet(o_state, i_msg.id); set != o_state.sets.end()) {
    edited(o_state);
    set->on = i_msg.on;
  }
}

// The two sets exchange their places and their orders.
void on(const SetMoved& i_msg, FiltersState& o_state, Outs&) {
  const auto set = findSet(o_state, i_msg.id);
  if (set == o_state.sets.end() ||
      (i_msg.step == FILTER_STEP_UP && set == o_state.sets.begin()) ||
      (i_msg.step == FILTER_STEP_DOWN && set + 1 == o_state.sets.end())) {
    return;
  }
  edited(o_state);
  const auto other = i_msg.step == FILTER_STEP_UP ? set - 1 : set + 1;
  std::swap(set->order, other->order);
  std::iter_swap(set, other);
  // Two windows may have given two sets one order.
  const bool sorted =
      std::ranges::adjacent_find(o_state.sets, std::ranges::greater_equal{},
                                 &NamedFilters::order) == o_state.sets.end();
  if (!sorted) {
    int64_t order = 0;
    for (NamedFilters& one : o_state.sets) {
      one.order = ++order;
    }
  }
}

void on(const SetRemoved& i_msg, FiltersState& o_state, Outs& o_out) {
  const auto set = findSet(o_state, i_msg.id);
  if (set == o_state.sets.end() || o_state.sets.size() == 1U) {
    return;
  }
  edited(o_state);
  o_state.sets.erase(set);
  if (std::erase(o_state.closed, i_msg.id) > 0U) {
    o_out.emplace_back(SetsClosedChanged{});
  }
}

void on(const SetOpened& i_msg, FiltersState& o_state, Outs& o_out) {
  if (FilterSets::find(o_state.sets, i_msg.id) == nullptr) {
    return;
  }
  const bool closed =
      std::ranges::find(o_state.closed, i_msg.id) != o_state.closed.end();
  if (closed != i_msg.open) {
    return;
  }
  if (i_msg.open) {
    std::erase(o_state.closed, i_msg.id);
  } else {
    o_state.closed.push_back(i_msg.id);
  }
  o_out.emplace_back(SetsClosedChanged{});
}

void on(const SetsImported& i_msg, FiltersState& o_state, Outs&) {
  edited(o_state);
  for (const NamedFilters& imported : i_msg.sets) {
    NamedFilters set = imported;
    // The staging window has refused what does not fit. A plugin may have
    // added filters since.
    if (FilterSets::count(o_state.sets) + set.items.size() >
        FilterSets::MOST_FILTERS) {
      continue;
    }
    std::string name = base::UniqueName::tidy(set.name);
    if (name.empty()) {
      name = IMPORTED_SET_NAME;
    }
    set.name = base::UniqueName::free(name, FilterSets::names(o_state.sets));
    set.id = freeId(o_state, {});
    set.order = largestOrder(o_state.sets) + 1;
    number(o_state, set);
    o_state.sets.push_back(std::move(set));
  }
}

// What the plugin's text is checked against (ApplyPlan) makes the names not
// empty and each once.
void on(const SetsPut& i_msg, FiltersState& o_state, Outs& o_out) {
  std::vector<std::string> wanted;
  wanted.reserve(i_msg.sets.size());
  for (const NamedFilters& set : i_msg.sets) {
    wanted.push_back(set.name);
  }
  const auto pairs =
      base::UniqueName::pairs(FilterSets::names(o_state.sets), wanted);
  Sets next = i_msg.replaceAll ? Sets{} : o_state.sets;
  // The IDs of i_msg.sets here, in their order.
  std::vector<SetId> ids;
  for (size_t at = 0U; at < i_msg.sets.size(); ++at) {
    const auto pair = pairs[at];
    const NamedFilters* const old = pair ? &o_state.sets[*pair] : nullptr;
    NamedFilters set = i_msg.sets[at];
    if (old != nullptr && sameContent(*old, set)) {
      set = *old;
    } else {
      set.id = old != nullptr ? old->id : freeId(o_state, next);
      set.order =
          old != nullptr
              ? old->order
              : std::max(largestOrder(o_state.sets), largestOrder(next)) + 1;
      number(o_state, set);
    }
    ids.push_back(set.id);
    const auto there = std::ranges::find(next, set.id, &NamedFilters::id);
    if (there != next.end()) {
      *there = std::move(set);
    } else {
      next.push_back(std::move(set));
    }
  }
  if (next.empty()) {
    return;  // one set must stay
  }
  // With replaceAll, next is in the order of the text. Orders that say
  // otherwise are given again.
  if (i_msg.replaceAll &&
      std::ranges::adjacent_find(next, std::ranges::greater_equal{},
                                 &NamedFilters::order) != next.end()) {
    int64_t order = 0;
    for (NamedFilters& one : next) {
      one.order = ++order;
    }
  }
  edited(o_state);
  o_state.sets = std::move(next);
  const size_t closed = std::erase_if(o_state.closed, [&o_state](SetId i_id) {
    return FilterSets::find(o_state.sets, i_id) == nullptr;
  });
  if (closed > 0U) {
    o_out.emplace_back(SetsClosedChanged{});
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

// The sets before a message, and after it.
struct SetsChange {
  const Sets& before;
  const Sets& after;
};

// The sets that are new or not as they were, and those that are gone.
SetsChanged changes(const SetsChange& i_sets) {
  const auto& [before, after] = i_sets;
  SetsChanged changed;
  for (const NamedFilters& set : after) {
    const NamedFilters* const old = FilterSets::find(before, set.id);
    if (old == nullptr || *old != set) {
      changed.changed.push_back(set.id);
    }
  }
  for (const NamedFilters& set : before) {
    if (FilterSets::find(after, set.id) == nullptr) {
      changed.removed.push_back(set.id);
    }
  }
  return changed;
}

// Whether the sets that came in apply at once, as Apply does.
bool appliesAtOnce(const FiltersMsg& i_msg,
                   const std::vector<FilterItem>& i_before,
                   const std::vector<FilterItem>& i_after) {
  if (const auto* const imported = std::get_if<SetsImported>(&i_msg)) {
    return std::ranges::any_of(imported->sets, &NamedFilters::on);
  }
  return std::holds_alternative<SetsPut>(i_msg) && i_before != i_after;
}

}  // namespace

mvu::Step<FiltersState, FiltersOut> FiltersUpdate::apply(
    FiltersState i_state, const FiltersMsg& i_msg) {
  Outs out;
  const Sets before = i_state.sets;
  std::visit([&i_state, &out](const auto& i_one) { on(i_one, i_state, out); },
             i_msg);
  if (before != i_state.sets) {
    const std::vector<FilterItem> active = std::move(i_state.active);
    i_state.active = FilterSets::active(i_state.sets);
    out.emplace_back(changes({.before = before, .after = i_state.sets}));
    if (appliesAtOnce(i_msg, active, i_state.active)) {
      on(FiltersApplyPressed{}, i_state, out);
    }
  }
  // Color filters take effect at once, so they are checked at once.
  i_state.colorError = colorErrorOf(i_state);
  return {std::move(i_state), std::move(out)};
}

}  // namespace iv::logcat
