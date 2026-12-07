#pragma once

#include <cstdint>
#include <string_view>

#include "iv/logcat/api/Row.h"

namespace iv::bench {

// Checks rows of logs made by scripts/log_gen.py, each by itself. A message
// ends with " @FILE:LINE#CRC": where the line is, and the CRC-32 of
// "time|pid|tid|level|tag|message-before-the-marker". A line that is not logcat
// has no marker, and is right if it has only a message.
class RowChecker {
 public:
  // Whether the row is the line its id says, with the content it was given.
  static bool isRight(const logcat::Row& i_row);

 private:
  // The CRC-32 used by zlib, taken further from i_crc.
  static uint32_t addToCrc(const uint32_t i_crc, const std::string_view i_text);
};

}  // namespace iv::bench
