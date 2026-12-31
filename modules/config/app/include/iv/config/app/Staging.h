#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "iv/config/app/ConfigCatalog.h"
#include "iv/kvstorage/DocumentCodec.h"

namespace iv::config {

// One item of an import, such as a filter set.
struct StagedItem {
  kvstorage::Item item;
  std::vector<RowText> rows;  // how each row is shown
  bool take = true;
};

// The items of one list of an import.
struct StagedList {
  std::string id;
  std::string title;
  std::string labelKey;
  std::string switchKey;
  bool rowsRenamed = false;
  std::vector<StagedItem> items;
  std::vector<std::string> taken;  // the names that the app has
  size_t room = NO_LIMIT;
};

// The settings of one part of an import.
struct StagedSettings {
  std::string title;
  std::string summary;  // the values, in one text
  std::vector<kvstorage::SettingsTable> tables;
  bool take = true;
};

// What an import holds.
struct StagedContent {
  std::vector<StagedList> lists;
  std::vector<StagedSettings> settings;
  std::vector<std::string> skipped;  // what the app cannot read, and why
};

}  // namespace iv::config
