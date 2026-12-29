#include "iv/logcat/app/AppSettings.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "iv/kvstorage/Value.h"
#include "iv/logcat/app/RecentList.h"
#include "iv/logcat/app/filters/FilterRules.h"
#include "iv/ui/UserColor.h"

namespace iv::logcat {
namespace {

constexpr std::string_view FILTERS_SECTION = "logcat.filters";
constexpr std::string_view RECENT_SECTION = "logcat.recent";
constexpr std::string_view TOGGLES_SECTION = "logcat.toggles";
constexpr std::string_view VIEW_SECTION = "logcat.view";
constexpr std::string_view TABLE_BORDERS_KEY = "tableBorders";
constexpr std::string_view RECENT_SHOWN_KEY = "recentValues";
constexpr std::string_view SEARCH_CASE_KEY = "searchMatchCase";
constexpr std::string_view SEARCH_REGEX_KEY = "searchRegex";
constexpr std::string_view FILTERS_KEY = "filters";
constexpr std::string_view SEARCH_KEY = "search";
constexpr std::string_view LEVEL_LETTERS = "?VDIWEFS";

constexpr std::array<std::string_view, QUICK_FIELD_MAX> QUICK_KEYS = {
    "pid", "tid", "tag", "message"};
constexpr std::array<std::string_view, QUICK_FIELD_MAX> QUICK_CASE_KEYS = {
    "pidMatchCase", "tidMatchCase", "tagMatchCase", "messageMatchCase"};

constexpr std::array<std::string_view, LOG_VIEW_KIND_MAX> MAX_LINES_KEYS = {
    "pageMaxLines", "widgetMaxLines"};

// The text of the kind in a record, in the order of FilterKind.
constexpr std::array<std::string_view, FILTER_KIND_MAX> KIND_NAMES = {
    "positive", "negative", "color"};

// The patterns of a predicate: the key of each, and where it is.
struct PatternField {
  std::string_view key;
  std::string_view ignoreCaseKey;
  std::optional<TextMatch> Predicate::* member;
};

constexpr std::array<PatternField, 5> PATTERN_FIELDS = {{
    {"pid", "pidIgnoreCase", &Predicate::pid},
    {"tid", "tidIgnoreCase", &Predicate::tid},
    {"tag", "tagIgnoreCase", &Predicate::tag},
    {"message", "messageIgnoreCase", &Predicate::message},
    {"line", "lineIgnoreCase", &Predicate::line},
}};

const std::string* textOf(const kvstorage::Record& i_record,
                          const std::string_view i_key) {
  const kvstorage::Scalar* const scalar = i_record.find(i_key);
  return scalar == nullptr ? nullptr : std::get_if<std::string>(scalar);
}

bool flagOf(const kvstorage::Record& i_record, const std::string_view i_key,
            const bool i_default) {
  const kvstorage::Scalar* const scalar = i_record.find(i_key);
  const bool* const flag =
      scalar == nullptr ? nullptr : std::get_if<bool>(scalar);
  return flag == nullptr ? i_default : *flag;
}

LevelMask levelsOf(const std::string_view i_letters) {
  LevelMask mask = 0U;
  for (const char letter : i_letters) {
    const size_t at = LEVEL_LETTERS.find(letter);
    if (at != std::string_view::npos && at != 0U) {
      mask = static_cast<LevelMask>(mask | (1U << at));
    }
  }
  return mask;
}

std::string lettersOf(const LevelMask i_levels) {
  std::string letters;
  for (size_t level = 1U; level < LEVEL_LETTERS.size(); ++level) {
    if ((i_levels & (1U << level)) != 0U) {
      letters += LEVEL_LETTERS[level];
    }
  }
  return letters;
}

// The color of a filter. Version 1 kept the number of a mark, which a user
// color takes the place of. Later versions keep its name.
std::optional<ui::UserColor> colorOf(const kvstorage::Record& i_record,
                                     const int64_t i_version) {
  const kvstorage::Scalar* const color = i_record.find("color");
  if (color == nullptr) {
    return std::nullopt;
  }
  if (i_version <= 1) {
    const int64_t* const number = std::get_if<int64_t>(color);
    if (number == nullptr || *number < 0 || *number >= ui::MARK_COLOR_MAX) {
      return std::nullopt;
    }
    return ui::UserColors::fromMark(static_cast<ui::MarkColor>(*number));
  }
  const std::string* const name = std::get_if<std::string>(color);
  return name == nullptr ? std::nullopt : ui::UserColors::find(*name);
}

// A filter, or none for a record with a kind that is not known.
std::optional<FilterItem> itemOf(const kvstorage::Record& i_record,
                                 const int64_t i_version) {
  const std::string* const kind = textOf(i_record, "kind");
  if (kind == nullptr) {
    return std::nullopt;
  }
  FilterItem item;
  bool known = false;
  for (size_t at = 0U; at < KIND_NAMES.size(); ++at) {
    if (*kind == KIND_NAMES[at]) {
      item.filter.kind = static_cast<FilterKind>(at);
      known = true;
    }
  }
  if (!known) {
    return std::nullopt;
  }
  item.filter.enabled = flagOf(i_record, "enabled", true);
  if (const std::string* const name = textOf(i_record, "name")) {
    item.name = *name;
  }
  item.color = colorOf(i_record, i_version);
  if (const std::string* const style = textOf(i_record, "style")) {
    item.style =
        ui::UserColors::findStyle(*style).value_or(ui::USER_COLOR_STYLE_TEXT);
  }
  if (const std::string* const levels = textOf(i_record, "levels")) {
    item.filter.when.levels = levelsOf(*levels);
  }
  for (const PatternField& field : PATTERN_FIELDS) {
    if (const std::string* const pattern = textOf(i_record, field.key)) {
      item.filter.when.*field.member =
          TextMatch{*pattern, flagOf(i_record, field.ignoreCaseKey, false)};
    }
  }
  return FilterRules::normalized(std::move(item));
}

kvstorage::Record recordOf(const FilterItem& i_item) {
  std::vector<kvstorage::Field> fields;
  fields.emplace_back("kind", std::string(KIND_NAMES[i_item.filter.kind]));
  if (!i_item.filter.enabled) {
    fields.emplace_back("enabled", false);
  }
  if (!i_item.name.empty()) {
    fields.emplace_back("name", i_item.name);
  }
  if (i_item.color) {
    fields.emplace_back("color", ui::UserColors::name(*i_item.color));
  }
  if (i_item.style != ui::USER_COLOR_STYLE_TEXT) {
    fields.emplace_back("style",
                        std::string(ui::UserColors::styleName(i_item.style)));
  }
  if (i_item.filter.when.levels != 0U) {
    fields.emplace_back("levels", lettersOf(i_item.filter.when.levels));
  }
  for (const PatternField& field : PATTERN_FIELDS) {
    const std::optional<TextMatch>& match = i_item.filter.when.*field.member;
    if (!match) {
      continue;
    }
    fields.emplace_back(std::string(field.key), match->pattern);
    if (match->ignoreCase) {
      fields.emplace_back(std::string(field.ignoreCaseKey), true);
    }
  }
  return kvstorage::Record{std::move(fields)};
}

// The version of a section, or 0 if there is none.
int64_t versionOf(const kvstorage::Store& i_store,
                  const std::string_view i_section) {
  const kvstorage::Section* const section = i_store.section(i_section);
  return section == nullptr ? 0 : section->version();
}

void readFilters(const kvstorage::Store& i_store, FiltersState& o_state) {
  const int64_t version = versionOf(i_store, FILTERS_SECTION);
  o_state.keepList = version <= AppSettings::FILTERS_VERSION;
  const std::optional<kvstorage::Value> value =
      i_store.get({std::string(FILTERS_SECTION), std::string(FILTERS_KEY)});
  const auto* const records =
      value ? std::get_if<kvstorage::Records>(&*value) : nullptr;
  if (records == nullptr) {
    return;
  }
  for (const kvstorage::Record& record : *records) {
    std::optional<FilterItem> item = itemOf(record, version);
    if (item) {
      item->filter.id = ++o_state.lastId;
      o_state.items.push_back(std::move(*item));
    }
  }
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
  return {std::string(VIEW_SECTION), std::string(i_key)};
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

AppState AppSettings::read(const kvstorage::Store* const i_store) {
  AppState state;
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

std::vector<Cmd> AppSettings::filterList(const FiltersState& i_state) {
  kvstorage::Records records;
  records.reserve(i_state.items.size());
  for (const FilterItem& item : i_state.items) {
    records.push_back(recordOf(item));
  }
  std::vector<Cmd> cmds;
  cmds.emplace_back(PutVersion{std::string(FILTERS_SECTION), FILTERS_VERSION});
  cmds.emplace_back(
      PutSetting{{std::string(FILTERS_SECTION), std::string(FILTERS_KEY)},
                 std::move(records)});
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
  cmds.emplace_back(PutVersion{std::string(VIEW_SECTION), VIEW_VERSION});
  cmds.emplace_back(PutSetting{viewKey(MAX_LINES_KEYS.at(i_view)),
                               int64_t{i_state.maxLines.at(i_view)}});
  return cmds;
}

std::vector<Cmd> AppSettings::tableBorders(const AppState& i_state) {
  std::vector<Cmd> cmds;
  cmds.emplace_back(PutVersion{std::string(VIEW_SECTION), VIEW_VERSION});
  cmds.emplace_back(
      PutSetting{viewKey(TABLE_BORDERS_KEY), i_state.tableBorders});
  return cmds;
}

std::vector<Cmd> AppSettings::recentShown(const AppState& i_state) {
  std::vector<Cmd> cmds;
  cmds.emplace_back(PutVersion{std::string(VIEW_SECTION), VIEW_VERSION});
  cmds.emplace_back(
      PutSetting{viewKey(RECENT_SHOWN_KEY), i_state.filters.keepsRecent});
  return cmds;
}

}  // namespace iv::logcat
