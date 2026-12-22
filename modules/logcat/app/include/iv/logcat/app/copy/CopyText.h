#pragma once

#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>

#include "iv/logcat/api/Row.h"
#include "iv/logcat/app/copy/CopyAs.h"

namespace iv::logcat {

// What a copy puts on the clipboard.
struct CopiedText {
  std::string text;
  // The values in it: one per line, or for a filter one per different value.
  uint64_t valueCount = 0U;
};

// The text of copied rows. The rules are in docs/features/app-ui/INTENT.md,
// "Moving through the log".
class CopyText {
 public:
  // The rows, by row number, as i_as asks. i_files are the names of the files
  // by LineId::segment.
  static CopiedText of(const std::map<uint64_t, Row>& i_rows, CopyAs i_as,
                       std::span<const std::string> i_files);

  // One field of a row. Empty when the row does not have it.
  static std::string valueOf(const Row& i_row, CopyField i_field,
                             std::span<const std::string> i_files);

  // i_text with a '\' before each character that RE2 gives a meaning to.
  static std::string escaped(std::string_view i_text);
};

}  // namespace iv::logcat
