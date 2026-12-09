#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>

#include "iv/logcat/core/LogLine.h"

namespace iv::logcat {

// The fields of a line that a block keeps as numbers into a dictionary of its
// own, in the order of the filters' fields.
enum ColumnField : uint8_t {
  COLUMN_PID = 0,
  COLUMN_TID,
  COLUMN_TAG,
  COLUMN_FIELD_MAX,
};

// The size of a time of day as the lines have it, HH:MM:SS.mmm.
inline constexpr size_t CLOCK_TEXT_SIZE = 12U;
// The number of a field of a line that has none: one that is not logcat.
inline constexpr uint32_t NO_FIELD_NUMBER =
    std::numeric_limits<uint32_t>::max();

// Which columns a block has decoded, or which a filter needs. The levels are
// always there.
struct ColumnSet {
  std::array<bool, COLUMN_FIELD_MAX> fields{};  // the numbers of each field
  bool messages = false;
  bool clocks = false;  // with the fields and the messages, a whole line

  // Whether every column of i_needed is in this.
  bool has(const ColumnSet& i_needed) const {
    for (size_t field = 0U; field < COLUMN_FIELD_MAX; ++field) {
      if (i_needed.fields[field] && !fields[field]) {
        return false;
      }
    }
    return (!i_needed.messages || messages) && (!i_needed.clocks || clocks);
  }

  void add(const ColumnSet& i_other) {
    for (size_t field = 0U; field < COLUMN_FIELD_MAX; ++field) {
      fields[field] = fields[field] || i_other.fields[field];
    }
    messages = messages || i_other.messages;
    clocks = clocks || i_other.clocks;
  }
};

// A block as its columns, which a filter looks at without building a line for
// each: what FilterEvaluator::evaluate reads. The block must outlive the call.
class ColumnSource {
 public:
  ColumnSource() = default;
  ColumnSource(const ColumnSource&) = default;
  ColumnSource(ColumnSource&&) = default;
  ColumnSource& operator=(const ColumnSource&) = default;
  ColumnSource& operator=(ColumnSource&&) = default;
  virtual ~ColumnSource() = default;

  virtual size_t columnLineCount() const = 0;
  virtual ColumnSet columnsDecoded() const = 0;
  // A LogLevel for each line.
  virtual std::span<const uint8_t> columnLevels() const = 0;
  // For each line, a number into columnDictionary, or NO_FIELD_NUMBER for a
  // line that is not logcat. Empty if the field was not decoded.
  virtual std::span<const uint32_t> columnNumbers(
      ColumnField i_field) const = 0;
  virtual std::span<const std::string_view> columnDictionary(
      ColumnField i_field) const = 0;
  // Only if messages were decoded.
  virtual std::string_view columnMessage(size_t i_line) const = 0;
  // Also only if messages were decoded: all of them as they are kept, joined by
  // '\n', and where the message of each line is in it, which is from its start
  // to before its end. A line's message has no '\n'.
  virtual std::string_view columnMessages() const = 0;
  virtual std::span<const uint32_t> columnMessageStarts() const = 0;
  virtual std::span<const uint32_t> columnMessageEnds() const = 0;
  // The whole line as the decoded fields have it, which is the line only if
  // all the columns were decoded. o_clock holds the time's text, and must stay
  // as long as the line is used.
  virtual LogLine columnLine(
      size_t i_line, std::array<char, CLOCK_TEXT_SIZE>& o_clock) const = 0;
};

}  // namespace iv::logcat
