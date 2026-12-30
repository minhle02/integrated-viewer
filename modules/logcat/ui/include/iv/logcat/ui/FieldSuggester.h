#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "iv/logcat/app/filters/QuickField.h"

namespace iv::logcat {

// One row of the drop-down of a field.
struct FieldRow {
  std::string text;
  // Dimmed, at the right.
  std::string detail;
  // The byte offsets of the characters to mark, from the smallest.
  std::vector<size_t> marks;
  // Has the chip "Did you mean".
  bool guess = false;
  // Belongs to the row before it.
  bool indent = false;
};

// Rows of one kind. It may have no heading.
struct FieldGroup {
  std::string heading;
  std::vector<FieldRow> rows;
};

struct FieldRows {
  std::vector<FieldGroup> groups;
  // Said under all the rows.
  std::string note;
};

// A field that has the keyboard.
struct FieldText {
  QuickField field = QUICK_FIELD_PID;
  std::string_view text;
  size_t cursor = 0U;  // in bytes
};

// A new text for a field, and its cursor.
struct FieldEdit {
  std::string text;
  size_t cursor = 0U;
};

// The port for what suggests values for the fields of the quick filter and of
// the filter dialog, which are the plugins. There may be none.
class FieldSuggester {
 public:
  FieldSuggester() = default;
  FieldSuggester(const FieldSuggester&) = delete;
  FieldSuggester& operator=(const FieldSuggester&) = delete;
  virtual ~FieldSuggester() = default;

  // The field that has the keyboard, in each frame. None: no field has it.
  virtual void see(const std::optional<FieldText>& i_field) = 0;
  // The rows for the field that was seen last. Valid until the next call.
  virtual const FieldRows& rows() = 0;
  // The pause in typing must not apply the text that was seen last.
  virtual bool isHeld() const = 0;
  // The user picked a row, counted through all the groups.
  virtual void pick(size_t i_row, const FieldText& i_now) = 0;
  // What a pick made of the text, once. None if there is nothing new, or if the
  // text is not the one that was picked for.
  virtual std::optional<FieldEdit> takeEdit(const FieldText& i_now) = 0;
};

}  // namespace iv::logcat
