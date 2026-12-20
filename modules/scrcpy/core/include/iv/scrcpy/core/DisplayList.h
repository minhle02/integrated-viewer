#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace iv::scrcpy {

// A screen of a device.
struct Display {
  uint32_t id = 0U;
  uint32_t width = 0U;
  uint32_t height = 0U;

  bool operator==(const Display&) const = default;
};

// What the server writes, line by line: the displays when it is asked to list
// them, and its errors.
class DisplayList {
 public:
  // A line such as "    --display-id=0    (800x1340)". Nothing for any other.
  static std::optional<Display> parse(const std::string_view i_line);

  // The message of a line such as "[server] ERROR: Could not open video
  // stream". Nothing for any other.
  static std::optional<std::string> serverError(const std::string_view i_line);
};

}  // namespace iv::scrcpy
