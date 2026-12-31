#pragma once

#include <string>
#include <variant>
#include <vector>

#include "iv/kvstorage/DocumentCodec.h"

namespace iv::config {

struct SetClipboard {
  std::string text;
};
struct SaveFile {
  std::string name;
  std::string text;
};
// The user picks a file to import.
struct ChooseFile {};
// Reads pasted text.
struct ReadText {
  std::string text;
};
// The items of an import go to the owner of their list.
struct AddItems {
  std::string list;
  std::vector<kvstorage::Item> items;
};
// The settings wait for the next start.
struct KeepPending {
  std::vector<kvstorage::SettingsTable> tables;
};
struct Reload {};

using ConfigCmd = std::variant<SetClipboard, SaveFile, ChooseFile, ReadText,
                               AddItems, KeepPending, Reload>;

}  // namespace iv::config
