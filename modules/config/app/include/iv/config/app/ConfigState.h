#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/config/app/Snapshot.h"
#include "iv/config/app/Staging.h"

namespace iv::config {

enum ImportTab : uint8_t {
  IMPORT_TAB_FILE = 0,
  IMPORT_TAB_TEXT,
  IMPORT_TAB_MAX,
};

struct Closed {};
// The window where the user picks what to export.
struct Exporting {
  Snapshot snapshot;
  // The list whose items the user picks, or none: the user picks parts.
  std::optional<std::string> list;
  // For each item of that list, or for each list and then each settings part.
  std::vector<bool> take;
};
// The text that went to the clipboard.
struct Copied {
  std::string text;
};
struct Importing {
  ImportTab tab = IMPORT_TAB_FILE;
  std::string text;   // of the tab From text
  std::string error;  // why the last text or file was not read
};
struct Staged {
  std::string source;  // the name of the file, or "pasted text"
  StagedContent content;
  Importing back;
};

using ConfigWindowState =
    std::variant<Closed, Exporting, Copied, Importing, Staged>;

struct ConfigState {
  ConfigWindowState window;
  // An import or an apply waits for the next start.
  bool restartNeeded = false;
};

}  // namespace iv::config
