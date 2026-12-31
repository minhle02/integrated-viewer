#include "iv/logcat/app/filters/FilterRecords.h"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/app/filters/FilterRules.h"
#include "iv/ui/UserColor.h"

namespace iv::logcat {
namespace {

constexpr std::string_view LEVEL_LETTERS = "?VDIWEFS";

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

}  // namespace

std::optional<FilterItem> FilterRecords::itemOf(
    const kvstorage::Record& i_record, const int64_t i_version) {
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

kvstorage::Record FilterRecords::recordOf(const FilterItem& i_item) {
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

kvstorage::Record FilterRecords::headerOf(const NamedFilters& i_set) {
  std::vector<kvstorage::Field> fields;
  fields.emplace_back("name", i_set.name);
  fields.emplace_back("on", i_set.on);
  fields.emplace_back("order", i_set.order);
  return kvstorage::Record{std::move(fields)};
}

kvstorage::Records FilterRecords::recordsOf(const NamedFilters& i_set) {
  kvstorage::Records records;
  records.reserve(i_set.items.size() + 1U);
  records.push_back(headerOf(i_set));
  for (const FilterItem& item : i_set.items) {
    records.push_back(recordOf(item));
  }
  return records;
}

std::optional<NamedFilters> FilterRecords::setOf(
    const std::span<const kvstorage::Record> i_records,
    const int64_t i_version) {
  if (i_records.empty()) {
    return std::nullopt;
  }
  const kvstorage::Record& header = i_records.front();
  const std::string* const name = textOf(header, "name");
  if (name == nullptr) {
    return std::nullopt;
  }
  NamedFilters set{.id = 0U,
                   .name = *name,
                   .on = flagOf(header, "on", true),
                   .order = 0,
                   .items = {}};
  if (const kvstorage::Scalar* const order = header.find("order")) {
    if (const int64_t* const number = std::get_if<int64_t>(order)) {
      set.order = *number;
    }
  }
  for (const kvstorage::Record& record : i_records.subspan(1U)) {
    if (std::optional<FilterItem> item = itemOf(record, i_version)) {
      set.items.push_back(std::move(*item));
    }
  }
  return set;
}

}  // namespace iv::logcat
