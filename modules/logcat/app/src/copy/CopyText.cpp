#include "iv/logcat/app/copy/CopyText.h"

#include <set>
#include <string>
#include <string_view>
#include <utility>

#include "iv/logcat/api/RowText.h"
#include "iv/logcat/app/copy/CopyLine.h"

namespace iv::logcat {
namespace {

// The characters with a meaning in RE2 outside of a class.
constexpr std::string_view SPECIAL = "\\.+*?()|[]{}^$";

// The values one under another, with nothing after the last.
CopiedText lines(const std::map<uint64_t, Row>& i_rows, const CopyField i_field,
                 const std::span<const std::string> i_files) {
  CopiedText copied;
  for (const auto& [number, row] : i_rows) {
    if (copied.valueCount != 0U) {
      copied.text += '\n';
    }
    copied.text += CopyText::valueOf(row, i_field, i_files);
    ++copied.valueCount;
  }
  return copied;
}

// Each different value once, in row order, as "(a)|(b)". Empty values are left
// out.
CopiedText filter(const std::map<uint64_t, Row>& i_rows,
                  const CopyField i_field,
                  const std::span<const std::string> i_files) {
  CopiedText copied;
  std::set<std::string> seen;
  for (const auto& [number, row] : i_rows) {
    std::string value = CopyText::valueOf(row, i_field, i_files);
    if (value.empty() || seen.contains(value)) {
      continue;
    }
    if (copied.valueCount != 0U) {
      copied.text += '|';
    }
    copied.text += '(';
    copied.text += CopyText::escaped(value);
    copied.text += ')';
    ++copied.valueCount;
    seen.insert(std::move(value));
  }
  return copied;
}

}  // namespace

CopiedText CopyText::of(const std::map<uint64_t, Row>& i_rows,
                        const CopyAs i_as,
                        const std::span<const std::string> i_files) {
  return i_as.filter ? filter(i_rows, i_as.field, i_files)
                     : lines(i_rows, i_as.field, i_files);
}

std::string CopyText::valueOf(const Row& i_row, const CopyField i_field,
                              const std::span<const std::string> i_files) {
  switch (i_field) {
    case COPY_FIELD_FILE:
      return i_row.id.segment < i_files.size() ? i_files[i_row.id.segment]
                                               : std::string();
    case COPY_FIELD_TIME:
      return std::string(RowText::time(i_row));
    case COPY_FIELD_PID:
      return std::string(RowText::of(i_row, i_row.pid));
    case COPY_FIELD_TID:
      return std::string(RowText::of(i_row, i_row.tid));
    case COPY_FIELD_LEVEL:
      return std::string(RowText::of(i_row, i_row.levelText));
    case COPY_FIELD_TAG:
      return std::string(RowText::of(i_row, i_row.tag));
    case COPY_FIELD_MESSAGE:
      return std::string(RowText::of(i_row, i_row.message));
    case COPY_FIELD_LINE:
    case COPY_FIELD_MAX:
      break;
  }
  return CopyLine::of(i_row);
}

std::string CopyText::escaped(const std::string_view i_text) {
  std::string out;
  out.reserve(i_text.size());
  for (const char letter : i_text) {
    if (SPECIAL.find(letter) != std::string_view::npos) {
      out += '\\';
    }
    out += letter;
  }
  return out;
}

}  // namespace iv::logcat
