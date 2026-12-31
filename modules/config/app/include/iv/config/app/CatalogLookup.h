#pragma once

#include <string_view>

#include "iv/config/app/ConfigCatalog.h"

namespace iv::config {

// Finds the part of a catalog for what a file holds.
class CatalogLookup {
 public:
  // The list part with the ID, or null.
  static const ListPart* list(const ConfigCatalog& i_catalog,
                              std::string_view i_id);
  // The settings part that allows the key, or null.
  static const SettingsPart* settings(const ConfigCatalog& i_catalog,
                                      const kvstorage::SettingKey& i_key);
  // The name of an item: its field "name", or empty.
  static std::string nameOf(const kvstorage::Item& i_item);
};

}  // namespace iv::config
