#pragma once

// The text fields of the quick filter and of the filter dialog, as the plugins
// see them, and the rows that they suggest for them.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "iv/plugin/core/Action.h"

namespace iv::plugin {

enum QuickSlot : uint8_t {
  QUICK_SLOT_PID = 0,
  QUICK_SLOT_TID,
  QUICK_SLOT_TAG,
  QUICK_SLOT_MESSAGE,
  QUICK_SLOT_MAX,
};

// The names of the slots in the plugins.
constexpr std::array<const char*, QUICK_SLOT_MAX> QUICK_SLOT_NAMES{
    "pid", "tid", "tag", "message"};

// A field that has the keyboard.
struct LogFieldText {
  QuickSlot slot = QUICK_SLOT_PID;
  std::string text;
  size_t cursor = 0U;  // in bytes
  bool operator==(const LogFieldText&) const = default;
};

// A new text for a field, and its cursor.
struct LogFieldEdit {
  std::string text;
  size_t cursor = 0U;
};

struct LogFieldRow {
  std::string text;
  std::string detail;
  std::vector<size_t> marks;  // byte offsets in text, from the smallest
  bool guess = false;
  bool indent = false;
  std::optional<FunctionRef> onPicked;
};

struct LogFieldGroup {
  std::string heading;
  std::vector<LogFieldRow> rows;
};

struct LogFieldRows {
  // The most rows that show in one drop-down, for all plugins together.
  static constexpr size_t MOST = 50U;

  std::vector<LogFieldGroup> groups;
  std::string note;
};

// From plugin.registerLogcatFieldListener.
struct LogFieldListener {
  std::array<bool, QUICK_SLOT_MAX> slots{};
  FunctionRef onEdit;
};

}  // namespace iv::plugin
