#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <vector>

#include "iv/kvstorage/DocumentCodec.h"
#include "iv/kvstorage/SettingKey.h"
#include "iv/kvstorage/Value.h"

namespace iv::config {

// The room of a list that has no limit.
inline constexpr size_t NO_LIMIT = std::numeric_limits<size_t>::max();

// How the staging window shows a row of an item, such as a filter.
struct RowText {
  std::string mark;    // a sign before the name, may be empty
  std::string detail;  // what the row does, such as its patterns
};

// A part that is a list of items, such as the filter sets. The functions
// belong to the owner of the list. The name of an item is its field "name".
struct ListPart {
  std::string id;         // the key in the file, such as "filter-sets"
  std::string title;      // "Filter sets"
  std::string note;       // what the export of all parts says it holds
  std::string rowsKey;    // the key of the rows in the file, such as "filters"
  std::string labelKey;   // the field of a row that names it
  std::string switchKey;  // the field of an item that is its switch, or empty
  int64_t version = 0;
  bool rowsRenamed = false;  // the staging window lets the user rename rows
  bool uniqueNames = false;  // an apply cannot give two items one name
  bool mayBeEmpty = false;   // the app can have no item
  // All items now.
  std::function<std::vector<kvstorage::Item>()> items;
  // The item as the owner reads it: without what it does not know. i_version
  // is the version of the file.
  std::function<kvstorage::Item(const kvstorage::Item&, int64_t)> clean;
  std::function<RowText(const kvstorage::Record&)> describe;
  // The rows that still fit, or NO_LIMIT.
  std::function<size_t()> room;
  // Adds the items of an import.
  std::function<void(std::vector<kvstorage::Item>)> add;
  // The items of an apply of a plugin: each replaces the one with its name. If
  // i_replaceAll, the items that are not here go.
  std::function<void(std::vector<kvstorage::Item>, bool i_replaceAll)> put;
};

// Keys of one section of the store that a part holds.
struct SectionKeys {
  std::string section;
  std::vector<std::string> keys;
};

// A part that is keys of the store, such as the theme. The next start reads
// what an import writes there.
struct SettingsPart {
  std::string title;  // "Appearance"
  std::string note;   // what the export of all parts says it holds
  // The newest version of its sections that the app reads.
  int64_t version = 1;
  // What an export reads.
  std::function<std::vector<SectionKeys>()> sections;
  // Whether an import can write the key.
  std::function<bool(const kvstorage::SettingKey&)> allows;
};

// The parts of the configuration that an app has.
struct ConfigCatalog {
  std::vector<ListPart> lists;
  std::vector<SettingsPart> settings;
};

}  // namespace iv::config
