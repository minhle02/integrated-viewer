#include "iv/logcat/app/AppSettings.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "iv/kvstorage/Value.h"
#include "iv/logcat/app/RecentList.h"
#include "iv/logcat/app/filters/FilterRecords.h"
#include "iv/logcat/app/filters/FilterSets.h"

namespace iv::logcat {
namespace {

constexpr std::string_view FILTERS_SECTION = "logcat.filters";
constexpr std::string_view RECENT_SECTION = "logcat.recent";
constexpr std::string_view TOGGLES_SECTION = "logcat.toggles";
constexpr std::string_view TABLE_BORDERS_KEY = "tableBorders";
constexpr std::string_view RECENT_SHOWN_KEY = "recentValues";
constexpr std::string_view SEARCH_CASE_KEY = "searchMatchCase";
constexpr std::string_view SEARCH_REGEX_KEY = "searchRegex";
constexpr std::string_view FILTERS_KEY = "filters";
constexpr std::string_view SET_KEY_PREFIX = "set-";
constexpr std::string_view CLOSED_SETS_KEY = "closedSets";
constexpr std::string_view SEARCH_KEY = "search";

constexpr std::array<std::string_view, QUICK_FIELD_MAX> QUICK_KEYS = {
    "pid", "tid", "tag", "message"};
constexpr std::array<std::string_view, QUICK_FIELD_MAX> QUICK_CASE_KEYS = {
    "pidMatchCase", "tidMatchCase", "tagMatchCase", "messageMatchCase"};

constexpr std::array<std::string_view, LOG_VIEW_KIND_MAX> MAX_LINES_KEYS = {
    "pageMaxLines", "widgetMaxLines"};

constexpr std::array<std::string_view, LOG_VIEW_KIND_MAX + 2> VIEW_KEYS = {
    MAX_LINES_KEYS[0], MAX_LINES_KEYS[1], TABLE_BORDERS_KEY, RECENT_SHOWN_KEY};

std::string setKeyOf(const SetId i_id) {
  return std::format("{}{:08x}", SET_KEY_PREFIX, i_id);
}

// The ID of the set that a key keeps, or none for another key.
std::optional<SetId> setIdOf(const std::string_view i_key) {
  if (!i_key.starts_with(SET_KEY_PREFIX)) {
    return std::nullopt;
  }
  const std::string_view digits = i_key.substr(SET_KEY_PREFIX.size());
  SetId id = 0U;
  const auto [end, error] =
      std::from_chars(digits.data(), digits.data() + digits.size(), id, 16);
  if (error != std::errc{} || end != digits.data() + digits.size() ||
      id == 0U) {
    return std::nullopt;
  }
  return id;
}

// The sets of a section of version 3 or later, in their order.
std::vector<NamedFilters> setsIn(const kvstorage::Section& i_section) {
  std::vector<NamedFilters> sets;
  for (const kvstorage::Entry& entry : i_section.entries()) {
    const std::optional<SetId> id = setIdOf(entry.key);
    const auto* const records =
        entry.value ? std::get_if<kvstorage::Records>(&*entry.value) : nullptr;
    if (!id || records == nullptr) {
      continue;
    }
    if (std::optional<NamedFilters> set =
            FilterRecords::setOf(*records, i_section.version())) {
      set->id = *id;
      sets.push_back(std::move(*set));
    }
  }
  std::ranges::sort(sets, {}, [](const NamedFilters& i_set) {
    return std::pair(i_set.order, i_set.id);
  });
  return sets;
}

// The filters of a section before the sets, as the items of the first set.
std::vector<FilterItem> listIn(const kvstorage::Section& i_section) {
  std::vector<FilterItem> items;
  const kvstorage::Value* const value = i_section.find(FILTERS_KEY);
  const auto* const records =
      value == nullptr ? nullptr : std::get_if<kvstorage::Records>(value);
  if (records == nullptr) {
    return items;
  }
  for (const kvstorage::Record& record : *records) {
    if (std::optional<FilterItem> item =
            FilterRecords::itemOf(record, i_section.version())) {
      items.push_back(std::move(*item));
    }
  }
  return items;
}

std::vector<SetId> closedIn(const kvstorage::Store& i_store) {
  std::vector<SetId> closed;
  const std::optional<kvstorage::Value> value =
      i_store.get({std::string(TOGGLES_SECTION), std::string(CLOSED_SETS_KEY)});
  const auto* const scalars =
      value ? std::get_if<kvstorage::List>(&*value) : nullptr;
  if (scalars == nullptr) {
    return closed;
  }
  for (const kvstorage::Scalar& scalar : *scalars) {
    if (const auto* const id = std::get_if<int64_t>(&scalar)) {
      closed.push_back(static_cast<SetId>(*id));
    }
  }
  return closed;
}

void readFilters(const kvstorage::Store& i_store, FiltersState& o_state) {
  const kvstorage::Section* const section = i_store.section(FILTERS_SECTION);
  const int64_t version = section == nullptr ? 0 : section->version();
  o_state.keepList = version <= AppSettings::FILTERS_VERSION;
  o_state.writeSets = version < AppSettings::FILTERS_VERSION;
  if (section != nullptr) {
    if (version < AppSettings::FILTERS_VERSION) {
      o_state.sets.front().items = listIn(*section);
    } else if (std::vector<NamedFilters> sets = setsIn(*section);
               !sets.empty()) {
      o_state.sets = std::move(sets);
    }
  }
  for (NamedFilters& set : o_state.sets) {
    for (FilterItem& item : set.items) {
      item.filter.id = ++o_state.lastId;
    }
  }
  o_state.active = FilterSets::active(o_state.sets);
  o_state.closed = closedIn(i_store);
}

RecentValues recentOf(const kvstorage::Store& i_store,
                      const std::string_view i_key) {
  RecentValues list;
  const std::optional<kvstorage::Value> value =
      i_store.get({std::string(RECENT_SECTION), std::string(i_key)});
  const auto* const scalars =
      value ? std::get_if<kvstorage::List>(&*value) : nullptr;
  if (scalars == nullptr) {
    return list;
  }
  for (const kvstorage::Scalar& scalar : *scalars) {
    const auto* const text = std::get_if<std::string>(&scalar);
    if (text != nullptr && !text->empty() &&
        text->size() <= RecentList::MAX_LENGTH &&
        list.size() < RecentList::MAX_COUNT) {
      list.push_back(*text);
    }
  }
  return list;
}

std::vector<Cmd> recentCmds(const std::string_view i_key,
                            const RecentValues& i_list) {
  kvstorage::List list;
  for (const std::string& text : i_list) {
    list.emplace_back(text);
  }
  std::vector<Cmd> cmds;
  cmds.emplace_back(
      PutVersion{std::string(RECENT_SECTION), AppSettings::RECENT_VERSION});
  cmds.emplace_back(PutSetting{
      {std::string(RECENT_SECTION), std::string(i_key)}, std::move(list)});
  return cmds;
}

// A flag that is not there, or is not a flag, is i_fallback.
bool flagOf(const kvstorage::Store& i_store, const kvstorage::SettingKey& i_key,
            const bool i_fallback) {
  const std::optional<kvstorage::Value> value = i_store.get(i_key);
  const bool* const flag = value ? std::get_if<bool>(&*value) : nullptr;
  return flag != nullptr ? *flag : i_fallback;
}

// A toggle that is not there, or is not a flag, is off.
bool toggleOf(const kvstorage::Store& i_store,
              const kvstorage::SettingKey& i_key) {
  return flagOf(i_store, i_key, false);
}

kvstorage::SettingKey toggleKey(const std::string_view i_key) {
  return {std::string(TOGGLES_SECTION), std::string(i_key)};
}

Cmd toggleCmd(const std::string_view i_key, const bool i_on) {
  return PutSetting{toggleKey(i_key), i_on};
}

kvstorage::SettingKey viewKey(const std::string_view i_key) {
  return {std::string(AppSettings::VIEW_SECTION), std::string(i_key)};
}

// A number that is not there, or does not fit, is the default.
uint32_t maxLinesOf(const kvstorage::Store& i_store,
                    const std::string_view i_key) {
  const std::optional<kvstorage::Value> value = i_store.get(viewKey(i_key));
  const int64_t* const lines = value ? std::get_if<int64_t>(&*value) : nullptr;
  return lines != nullptr && MaxLines::fits(*lines)
             ? static_cast<uint32_t>(*lines)
             : MaxLines::LEAST;
}

Cmd togglesVersion() {
  return PutVersion{std::string(TOGGLES_SECTION), AppSettings::TOGGLES_VERSION};
}

}  // namespace

std::span<const std::string_view> AppSettings::viewKeys() { return VIEW_KEYS; }

AppState AppSettings::read(const kvstorage::Store* const i_store,
                           const SetId i_seed) {
  AppState state;
  state.filters.nextSetId = i_seed;
  if (i_store == nullptr) {
    return state;
  }
  readFilters(*i_store, state.filters);
  for (size_t field = 0U; field < QUICK_FIELD_MAX; ++field) {
    state.filters.recent[field] = recentOf(*i_store, QUICK_KEYS[field]);
    state.filters.quickMatchCase[field] =
        toggleOf(*i_store, toggleKey(QUICK_CASE_KEYS[field]));
  }
  state.search.entered.ignoreCase =
      !toggleOf(*i_store, toggleKey(SEARCH_CASE_KEY));
  state.search.regex = toggleOf(*i_store, toggleKey(SEARCH_REGEX_KEY));
  state.search.recent = recentOf(*i_store, SEARCH_KEY);
  for (size_t view = 0U; view < LOG_VIEW_KIND_MAX; ++view) {
    state.maxLines[view] = maxLinesOf(*i_store, MAX_LINES_KEYS[view]);
  }
  state.tableBorders = toggleOf(*i_store, viewKey(TABLE_BORDERS_KEY));
  state.filters.keepsRecent = flagOf(*i_store, viewKey(RECENT_SHOWN_KEY), true);
  state.search.keepsRecent = state.filters.keepsRecent;
  return state;
}

std::vector<Cmd> AppSettings::filterSets(const FiltersState& i_state,
                                         const SetsChanged& i_changed) {
  std::vector<Cmd> cmds;
  cmds.emplace_back(PutVersion{std::string(FILTERS_SECTION), FILTERS_VERSION});
  for (const SetId id : i_changed.changed) {
    if (const NamedFilters* const set = FilterSets::find(i_state.sets, id)) {
      cmds.emplace_back(PutSetting{{std::string(FILTERS_SECTION), setKeyOf(id)},
                                   FilterRecords::recordsOf(*set)});
    }
  }
  for (const SetId id : i_changed.removed) {
    cmds.emplace_back(
        RemoveSetting{{std::string(FILTERS_SECTION), setKeyOf(id)}});
  }
  return cmds;
}

std::vector<Cmd> AppSettings::closedSets(const FiltersState& i_state) {
  kvstorage::List list;
  for (const SetId id : i_state.closed) {
    list.emplace_back(int64_t{id});
  }
  std::vector<Cmd> cmds;
  cmds.emplace_back(togglesVersion());
  cmds.emplace_back(
      PutSetting{{std::string(TOGGLES_SECTION), std::string(CLOSED_SETS_KEY)},
                 std::move(list)});
  return cmds;
}

std::vector<Cmd> AppSettings::quickRecent(const FiltersState& i_state,
                                          const QuickField i_field) {
  return recentCmds(QUICK_KEYS[i_field], i_state.recent[i_field]);
}

std::vector<Cmd> AppSettings::searchRecent(const SearchState& i_state) {
  return recentCmds(SEARCH_KEY, i_state.recent);
}

std::vector<Cmd> AppSettings::quickCase(const FiltersState& i_state) {
  std::vector<Cmd> cmds;
  cmds.emplace_back(togglesVersion());
  for (size_t field = 0U; field < QUICK_FIELD_MAX; ++field) {
    cmds.emplace_back(
        toggleCmd(QUICK_CASE_KEYS[field], i_state.quickMatchCase[field]));
  }
  return cmds;
}

std::vector<Cmd> AppSettings::searchOptions(const SearchState& i_state) {
  std::vector<Cmd> cmds;
  cmds.emplace_back(togglesVersion());
  cmds.emplace_back(toggleCmd(SEARCH_CASE_KEY, !i_state.entered.ignoreCase));
  cmds.emplace_back(toggleCmd(SEARCH_REGEX_KEY, i_state.regex));
  return cmds;
}

std::vector<Cmd> AppSettings::maxLines(const AppState& i_state,
                                       const LogViewKind i_view) {
  std::vector<Cmd> cmds;
  cmds.emplace_back(
      PutVersion{std::string(AppSettings::VIEW_SECTION), VIEW_VERSION});
  cmds.emplace_back(PutSetting{viewKey(MAX_LINES_KEYS.at(i_view)),
                               int64_t{i_state.maxLines.at(i_view)}});
  return cmds;
}

std::vector<Cmd> AppSettings::tableBorders(const AppState& i_state) {
  std::vector<Cmd> cmds;
  cmds.emplace_back(
      PutVersion{std::string(AppSettings::VIEW_SECTION), VIEW_VERSION});
  cmds.emplace_back(
      PutSetting{viewKey(TABLE_BORDERS_KEY), i_state.tableBorders});
  return cmds;
}

std::vector<Cmd> AppSettings::recentShown(const AppState& i_state) {
  std::vector<Cmd> cmds;
  cmds.emplace_back(
      PutVersion{std::string(AppSettings::VIEW_SECTION), VIEW_VERSION});
  cmds.emplace_back(
      PutSetting{viewKey(RECENT_SHOWN_KEY), i_state.filters.keepsRecent});
  return cmds;
}

}  // namespace iv::logcat
