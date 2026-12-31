#pragma once

#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "iv/config/app/ConfigCatalog.h"
#include "iv/kvstorage/DocumentCodec.h"
#include "iv/kvstorage/Store.h"

namespace iv::config {

// Settings of an import that wait for the next start, so that no window writes
// over them before. They are one configuration file text in the store.
class PendingImport {
 public:
  static constexpr std::string_view SECTION = "config.pending";
  static constexpr std::string_view KEY = "document";

  // Adds the tables to those that wait, key by key, and flushes the store.
  static void keep(kvstorage::Store& o_store,
                   std::span<const kvstorage::SettingsTable> i_tables);

  // Writes each waiting key that the catalog allows, and flushes the store. The
  // others stay. An app calls it before it reads any setting.
  static void apply(kvstorage::Store& o_store, const ConfigCatalog& i_catalog);

  // The tables that wait.
  static std::vector<kvstorage::SettingsTable> waiting(
      const kvstorage::Store& i_store);

  // The value that the next start has: the waiting one, else the stored one.
  static std::optional<kvstorage::Value> effective(
      const kvstorage::Store& i_store, const kvstorage::SettingKey& i_key);
};

}  // namespace iv::config
