#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace iv::scrcpy {

// A physical screen of a device, as the HWC (the hardware composer) knows it.
struct Display {
  uint32_t hwcId = 0U;
  // The id of SurfaceFlinger. It can be larger than 2^63.
  uint64_t surfaceFlingerId = 0U;
  // The id of Android's logical display: the id that the server takes.
  uint32_t logicalId = 0U;
  std::string name;  // the displayName, which can be empty

  bool operator==(const Display&) const = default;
};

// Reads what the device writes about its displays, and the errors of the
// server.
class DisplayList {
 public:
  // The text of the command of ServerArgs::listDisplays: the lines
  // "Display <SurfaceFlinger id> (HWC display <HWC id>) ..." of `dumpsys
  // SurfaceFlinger --display-id`, and the blocks "Display <logical id>:" of
  // `dumpsys display`. Gives each HWC display that has a logical display,
  // sorted by HWC id. A virtual display, an HWC display with no logical
  // display, and every other line are left out.
  static std::vector<Display> parse(const std::string_view i_text);

  // The message of a line such as "[server] ERROR: Could not open video
  // stream". Nothing for any other.
  static std::optional<std::string> serverError(const std::string_view i_line);
};

}  // namespace iv::scrcpy
