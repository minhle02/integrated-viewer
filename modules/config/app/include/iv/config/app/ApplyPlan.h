#pragma once

#include <expected>
#include <string>
#include <string_view>
#include <vector>

#include "iv/config/app/ConfigCatalog.h"
#include "iv/kvstorage/DocumentCodec.h"
#include "iv/kvstorage/Store.h"

namespace iv::config {

// The items of one list that an apply puts.
struct PlannedList {
  std::string id;
  std::vector<kvstorage::Item> items;
};

// What an apply of a plugin does.
struct Plan {
  std::vector<PlannedList> lists;
  // Only the values that the next start does not have yet.
  std::vector<kvstorage::SettingsTable> settings;
  std::vector<std::string> skipped;  // the lists and sections not read
};

// Checks the whole text of an apply before anything changes.
class ApplyPlan {
 public:
  // An error if the text cannot be read, if an item has no name, if two items
  // of a list with unique names have one name, if a list would be empty that
  // cannot be, or if it would not fit. With no store, no settings.
  static std::expected<Plan, std::string> read(std::string_view i_text,
                                               const ConfigCatalog& i_catalog,
                                               const kvstorage::Store* i_store,
                                               bool i_replaceAll);
};

}  // namespace iv::config
