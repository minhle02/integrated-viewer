#pragma once

#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <variant>

#include "iv/config/app/ConfigState.h"

namespace iv::config {

// Settings wait for the next start, such as after an apply of a plugin.
struct SettingsKept {};
struct ExportOpened {
  Snapshot snapshot;
  // The list whose items the user picks, or none: the user picks parts.
  std::optional<std::string> list;
  // The one item that is picked at first, or none: all are.
  std::optional<size_t> item;
};
struct ImportOpened {};
// The check box of an item or a part of the export window.
struct ChoiceToggled {
  size_t index = 0U;
};
struct CopyPressed {};
struct SavePressed {};
struct TabPicked {
  ImportTab tab = IMPORT_TAB_FILE;
};
struct TextEdited {
  std::string text;
};
struct ChooseFilePressed {};
struct NextPressed {};
// A file or a text was read.
struct DocumentRead {
  std::string source;
  std::expected<StagedContent, std::string> content;
};
// The name of an item of the staging window, or of one of its rows.
struct NameEdited {
  size_t list = 0U;
  size_t item = 0U;
  std::optional<size_t> row;
  std::string name;
};
// The check box of an item, or of a settings part.
struct TakeToggled {
  std::optional<size_t> list;  // none: a settings part
  size_t index = 0U;
};
// The switch of an item.
struct SwitchToggled {
  size_t list = 0U;
  size_t item = 0U;
};
struct BackPressed {};
struct ApplyPressed {};
struct CloseRequested {};
struct ReloadPressed {};

using ConfigMsg =
    std::variant<SettingsKept, ExportOpened, ImportOpened, ChoiceToggled,
                 CopyPressed, SavePressed, TabPicked, TextEdited,
                 ChooseFilePressed, NextPressed, DocumentRead, NameEdited,
                 TakeToggled, SwitchToggled, BackPressed, ApplyPressed,
                 CloseRequested, ReloadPressed>;

}  // namespace iv::config
