#include "iv/config/app/PendingImport.h"

#include <algorithm>
#include <string>
#include <utility>
#include <variant>

#include "iv/base/Log.h"
#include "iv/config/app/CatalogLookup.h"

namespace iv::config {
namespace {

kvstorage::SettingKey pendingKey() {
  return {std::string(PendingImport::SECTION), std::string(PendingImport::KEY)};
}

// Keeps the tables as the text that waits, or removes it if there are none.
void write(kvstorage::Store& o_store,
           std::vector<kvstorage::SettingsTable> i_tables) {
  if (i_tables.empty()) {
    o_store.remove(pendingKey());
    return;
  }
  const kvstorage::Document document{.format = kvstorage::DocumentCodec::FORMAT,
                                     .lists = {},
                                     .settings = std::move(i_tables)};
  const auto stored =
      o_store.set(pendingKey(), kvstorage::DocumentCodec::print(document));
  if (!stored) {
    IV_LOG_WARNING("the imported settings are not kept: {}",
                   stored.error().message);
  }
}

}  // namespace

std::vector<kvstorage::SettingsTable> PendingImport::waiting(
    const kvstorage::Store& i_store) {
  const std::optional<kvstorage::Value> value = i_store.get(pendingKey());
  const auto* const text = value ? std::get_if<std::string>(&*value) : nullptr;
  if (text == nullptr) {
    return {};
  }
  auto document = kvstorage::DocumentCodec::parse(*text);
  if (!document) {
    IV_LOG_WARNING("the imported settings cannot be read: {}",
                   document.error().message);
    return {};
  }
  return std::move(document->settings);
}

void PendingImport::keep(
    kvstorage::Store& o_store,
    const std::span<const kvstorage::SettingsTable> i_tables) {
  std::vector<kvstorage::SettingsTable> tables = waiting(o_store);
  for (const kvstorage::SettingsTable& added : i_tables) {
    const auto found = std::ranges::find(tables, added.section,
                                         &kvstorage::SettingsTable::section);
    if (found == tables.end()) {
      tables.push_back(added);
      continue;
    }
    found->values.setVersion(added.values.version());
    for (const kvstorage::Entry& entry : added.values.entries()) {
      if (entry.value) {
        found->values.set(entry.key, *entry.value);
      }
    }
  }
  write(o_store, std::move(tables));
  o_store.flush();
}

void PendingImport::apply(kvstorage::Store& o_store,
                          const ConfigCatalog& i_catalog) {
  const std::vector<kvstorage::SettingsTable> tables = waiting(o_store);
  if (tables.empty()) {
    return;
  }
  std::vector<kvstorage::SettingsTable> left;
  for (const kvstorage::SettingsTable& table : tables) {
    kvstorage::SettingsTable rest{.section = table.section, .values = {}};
    rest.values.setVersion(table.values.version());
    bool wrote = false;
    for (const kvstorage::Entry& entry : table.values.entries()) {
      if (!entry.value) {
        continue;
      }
      const kvstorage::SettingKey key{table.section, entry.key};
      if (CatalogLookup::settings(i_catalog, key) == nullptr) {
        rest.values.set(entry.key, *entry.value);
        continue;
      }
      const auto stored = o_store.set(key, *entry.value);
      if (!stored) {
        IV_LOG_WARNING("an imported setting is not kept: {}",
                       stored.error().message);
        continue;
      }
      wrote = true;
    }
    if (wrote && table.values.version() != 0) {
      o_store.setVersion(table.section, table.values.version());
    }
    if (!rest.values.entries().empty()) {
      left.push_back(std::move(rest));
    }
  }
  write(o_store, std::move(left));
  o_store.flush();
}

std::optional<kvstorage::Value> PendingImport::effective(
    const kvstorage::Store& i_store, const kvstorage::SettingKey& i_key) {
  for (const kvstorage::SettingsTable& table : waiting(i_store)) {
    if (table.section != i_key.section) {
      continue;
    }
    if (const kvstorage::Value* const value = table.values.find(i_key.key)) {
      return *value;
    }
  }
  return i_store.get(i_key);
}

}  // namespace iv::config
