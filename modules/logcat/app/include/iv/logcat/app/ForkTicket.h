#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include "iv/logcat/core/Filter.h"
#include "iv/logcat/core/TimeLimits.h"

namespace iv::logcat {

// What a window gives the new window that it forks its log into: the device,
// the capture to go on from, the quick filter and the time filter. As text, it
// is the same in a command line and in the address of a web page.
struct ForkTicket {
  std::string serial;
  // A file of VOLUME_ID_CAPTURES. Both windows run the same program, so they
  // have the same captures.
  std::filesystem::path capture;
  // The levels and the four fields with their case. Not the whole line.
  Predicate quick;
  TimeLimits time = {};

  // "v=1&serial=...&capture=...", with each value percent-encoded as UTF-8, and
  // only the fields that are set.
  std::string encode() const;

  // Nothing if the text is not a ticket of this version, or has no serial or no
  // capture.
  static std::optional<ForkTicket> decode(const std::string_view i_text);
};

}  // namespace iv::logcat
