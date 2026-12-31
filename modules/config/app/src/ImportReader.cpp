#include "iv/config/app/ImportReader.h"

#include <algorithm>
#include <format>
#include <utility>
#include <variant>
#include <vector>

#include "iv/config/app/CatalogLookup.h"
#include "iv/kvstorage/DocumentCodec.h"

namespace iv::config {
namespace {

constexpr std::string_view NOT_HERE = "this app does not have it";
constexpr std::string_view TOO_NEW = "from a newer version";

std::string textOf(const kvstorage::Scalar& i_scalar) {
  if (const bool* const flag = std::get_if<bool>(&i_scalar)) {
    return *flag ? "true" : "false";
  }
  if (const auto* const number = std::get_if<int64_t>(&i_scalar)) {
    return std::to_string(*number);
  }
  if (const auto* const number = std::get_if<double>(&i_scalar)) {
    return std::format("{}", *number);
  }
  return std::get<std::string>(i_scalar);
}

std::string textOf(const kvstorage::Value& i_value) {
  if (const auto* const list = std::get_if<kvstorage::List>(&i_value)) {
    std::string text;
    for (const kvstorage::Scalar& scalar : *list) {
      text += (text.empty() ? "" : ", ") + textOf(scalar);
    }
    return text.empty() ? "none" : text;
  }
  if (const bool* const flag = std::get_if<bool>(&i_value)) {
    return *flag ? "true" : "false";
  }
  if (const auto* const number = std::get_if<int64_t>(&i_value)) {
    return std::to_string(*number);
  }
  if (const auto* const number = std::get_if<double>(&i_value)) {
    return std::format("{}", *number);
  }
  if (const auto* const text = std::get_if<std::string>(&i_value)) {
    return *text;
  }
  return "";
}

// The item with its switch off.
kvstorage::Item switchedOff(kvstorage::Item i_item,
                            const std::string& i_switchKey) {
  if (i_switchKey.empty()) {
    return i_item;
  }
  std::vector<kvstorage::Field> fields = i_item.fields.fields();
  const auto found =
      std::ranges::find(fields, i_switchKey, &kvstorage::Field::first);
  if (found == fields.end()) {
    fields.emplace_back(i_switchKey, false);
  } else {
    found->second = false;
  }
  i_item.fields = kvstorage::Record{std::move(fields)};
  return i_item;
}

StagedList stagedList(const ListPart& i_part, const kvstorage::ItemList& i_list,
                      const int64_t i_version) {
  StagedList staged{.id = i_part.id,
                    .title = i_part.title,
                    .labelKey = i_part.labelKey,
                    .switchKey = i_part.switchKey,
                    .rowsRenamed = i_part.rowsRenamed,
                    .items = {},
                    .taken = {},
                    .room = i_part.room()};
  for (const kvstorage::Item& item : i_list.items) {
    StagedItem entry{
        .item = switchedOff(i_part.clean(item, i_version), i_part.switchKey),
        .rows = {},
        .take = true};
    for (const kvstorage::Record& row : entry.item.rows) {
      entry.rows.push_back(i_part.describe(row));
    }
    staged.items.push_back(std::move(entry));
  }
  for (const kvstorage::Item& item : i_part.items()) {
    staged.taken.push_back(CatalogLookup::nameOf(item));
  }
  return staged;
}

void addSettings(StagedContent& o_content, const SettingsPart& i_part,
                 const std::string& i_section, const int64_t i_version,
                 const kvstorage::Entry& i_entry,
                 const kvstorage::Value& i_value) {
  auto part = std::ranges::find(o_content.settings, i_part.title,
                                &StagedSettings::title);
  if (part == o_content.settings.end()) {
    o_content.settings.push_back(
        {.title = i_part.title, .summary = {}, .tables = {}, .take = true});
    part = o_content.settings.end() - 1;
  }
  auto table = std::ranges::find(part->tables, i_section,
                                 &kvstorage::SettingsTable::section);
  if (table == part->tables.end()) {
    part->tables.push_back({.section = i_section, .values = {}});
    table = part->tables.end() - 1;
    table->values.setVersion(i_version);
  }
  table->values.set(i_entry.key, i_value);
  if (!part->summary.empty()) {
    part->summary += " · ";
  }
  part->summary += std::format("{}: {}", i_entry.key, textOf(i_value));
}

}  // namespace

std::expected<StagedContent, std::string> ImportReader::read(
    const std::string_view i_text, const ConfigCatalog& i_catalog) {
  const auto document = kvstorage::DocumentCodec::parse(i_text);
  if (!document) {
    return std::unexpected(document.error().message);
  }
  StagedContent content;
  for (const kvstorage::ItemList& list : document->lists) {
    if (list.items.empty()) {
      continue;
    }
    const ListPart* const part = CatalogLookup::list(i_catalog, list.id);
    if (part == nullptr) {
      content.skipped.push_back(std::format("{}: {}", list.id, NOT_HERE));
      continue;
    }
    if (list.version > part->version) {
      content.skipped.push_back(std::format("{}: {}", part->title, TOO_NEW));
      continue;
    }
    content.lists.push_back(stagedList(
        *part, list, list.version == 0 ? part->version : list.version));
  }
  for (const kvstorage::SettingsTable& table : document->settings) {
    bool known = false;
    bool tooNew = false;
    for (const kvstorage::Entry& entry : table.values.entries()) {
      if (!entry.value) {
        continue;
      }
      const SettingsPart* const part =
          CatalogLookup::settings(i_catalog, {table.section, entry.key});
      if (part == nullptr) {
        continue;
      }
      known = true;
      if (table.values.version() > part->version) {
        tooNew = true;
        continue;
      }
      addSettings(
          content, *part, table.section,
          table.values.version() == 0 ? part->version : table.values.version(),
          entry, *entry.value);
    }
    if (tooNew) {
      content.skipped.push_back(std::format("{}: {}", table.section, TOO_NEW));
    } else if (!known && !table.values.entries().empty()) {
      content.skipped.push_back(std::format("{}: {}", table.section, NOT_HERE));
    }
  }
  if (content.lists.empty() && content.settings.empty() &&
      content.skipped.empty()) {
    return std::unexpected("the text holds no configuration");
  }
  return content;
}

}  // namespace iv::config
