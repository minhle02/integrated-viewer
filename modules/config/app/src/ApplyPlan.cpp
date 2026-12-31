#include "iv/config/app/ApplyPlan.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <optional>
#include <utility>

#include "iv/base/UniqueName.h"
#include "iv/config/app/CatalogLookup.h"
#include "iv/config/app/PendingImport.h"

namespace iv::config {
namespace {

size_t rowsOf(const std::vector<kvstorage::Item>& i_items) {
  size_t rows = 0U;
  for (const kvstorage::Item& item : i_items) {
    rows += item.rows.size();
  }
  return rows;
}

std::vector<std::string> namesOf(const std::vector<kvstorage::Item>& i_items) {
  std::vector<std::string> names;
  names.reserve(i_items.size());
  for (const kvstorage::Item& item : i_items) {
    names.push_back(base::UniqueName::tidy(CatalogLookup::nameOf(item)));
  }
  return names;
}

// Why the list cannot be put, or none.
std::optional<std::string> faultOf(const ListPart& i_part,
                                   const std::vector<kvstorage::Item>& i_items,
                                   const bool i_replaceAll) {
  const std::vector<std::string> names = namesOf(i_items);
  for (size_t at = 0U; at < names.size(); ++at) {
    if (names[at].empty()) {
      return std::format("{}: one has no name", i_part.title);
    }
    for (size_t other = 0U; i_part.uniqueNames && other < at; ++other) {
      if (base::UniqueName::same(names[at], names[other])) {
        return std::format("{}: two have the name '{}'", i_part.title,
                           names[at]);
      }
    }
  }
  if (i_items.empty() && i_replaceAll && !i_part.mayBeEmpty) {
    return std::format("{}: one must stay", i_part.title);
  }
  const size_t room = i_part.room();
  if (room == NO_LIMIT) {
    return std::nullopt;
  }
  const std::vector<kvstorage::Item> have = i_part.items();
  size_t after = rowsOf(i_items);
  if (!i_replaceAll) {
    // The items of the app that no item of the text replaces stay.
    const auto pairs = base::UniqueName::pairs(namesOf(have), names);
    for (size_t at = 0U; at < have.size(); ++at) {
      if (!std::ranges::contains(pairs, std::optional<size_t>(at))) {
        after += have[at].rows.size();
      }
    }
  }
  if (after > room + rowsOf(have)) {
    return std::format("{}: too many {}, the most is {}", i_part.title,
                       i_part.rowsKey, room + rowsOf(have));
  }
  return std::nullopt;
}

}  // namespace

std::expected<Plan, std::string> ApplyPlan::read(
    const std::string_view i_text, const ConfigCatalog& i_catalog,
    const kvstorage::Store* const i_store, const bool i_replaceAll) {
  const auto document = kvstorage::DocumentCodec::parse(i_text);
  if (!document) {
    return std::unexpected(document.error().message);
  }
  Plan plan;
  for (const kvstorage::ItemList& list : document->lists) {
    const ListPart* const part = CatalogLookup::list(i_catalog, list.id);
    if (part == nullptr || list.version > part->version) {
      plan.skipped.push_back(list.id);
      continue;
    }
    const int64_t version = list.version == 0 ? part->version : list.version;
    std::vector<kvstorage::Item> items;
    items.reserve(list.items.size());
    for (const kvstorage::Item& item : list.items) {
      items.push_back(part->clean(item, version));
    }
    if (std::optional<std::string> fault =
            faultOf(*part, items, i_replaceAll)) {
      return std::unexpected(std::move(*fault));
    }
    plan.lists.push_back({.id = list.id, .items = std::move(items)});
  }
  for (const kvstorage::SettingsTable& table : document->settings) {
    kvstorage::SettingsTable changed{.section = table.section, .values = {}};
    bool skipped = false;
    for (const kvstorage::Entry& entry : table.values.entries()) {
      if (!entry.value) {
        continue;
      }
      const kvstorage::SettingKey key{table.section, entry.key};
      const SettingsPart* const part = CatalogLookup::settings(i_catalog, key);
      if (part == nullptr || table.values.version() > part->version) {
        skipped = true;
        continue;
      }
      if (i_store == nullptr ||
          PendingImport::effective(*i_store, key) == entry.value) {
        continue;
      }
      changed.values.setVersion(
          table.values.version() == 0 ? part->version : table.values.version());
      changed.values.set(entry.key, *entry.value);
    }
    if (skipped) {
      plan.skipped.push_back(table.section);
    }
    if (!changed.values.entries().empty()) {
      plan.settings.push_back(std::move(changed));
    }
  }
  return plan;
}

}  // namespace iv::config
