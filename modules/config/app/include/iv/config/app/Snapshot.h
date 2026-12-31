#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "iv/kvstorage/DocumentCodec.h"

namespace iv::config {

// The items of a list part at one time.
struct ListSnapshot {
  std::string id;
  std::string title;
  std::string note;
  std::string rowsKey;
  int64_t version = 0;
  std::vector<kvstorage::Item> items;
};

// The values of a settings part at one time.
struct SettingsSnapshot {
  std::string title;
  std::string note;
  std::vector<kvstorage::SettingsTable> tables;
};

// What an export can write.
struct Snapshot {
  std::vector<ListSnapshot> lists;
  std::vector<SettingsSnapshot> settings;
};

}  // namespace iv::config
