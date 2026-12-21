#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace iv::scrcpy {

// What `dumpsys display` calls the screen that is part of the device.
inline constexpr std::string_view BUILT_IN_DEVICE = "Built-in Screen";

// A display of Android, as `dumpsys display` lists it.
struct Display {
  // The id that the server takes: the "mDisplayId" of the display.
  uint32_t id = 0U;
  // The size in pixels, as the display is turned now. Both are 0 when the
  // device does not say.
  uint32_t width = 0U;
  uint32_t height = 0U;
  // The name of the device that shows the display, which is the text of its
  // line "mPrimaryDisplayDevice=" between the "=" and the "(". Nothing when the
  // display has no such line, or the text is empty.
  std::optional<std::string> device;

  // The built-in screen, which the list puts first.
  bool isBuiltIn() const { return device == BUILT_IN_DEVICE; }

  bool operator==(const Display&) const = default;
};

// Reads what the device writes about its displays, and the errors of the
// server.
class DisplayList {
 public:
  // The text of `dumpsys display` (ServerArgs::listDisplays). It has a block
  // "Display <n>:" for each display. The id of a display is the line
  // "mDisplayId=<id>" of its block. Its size is the "real <w> x <h>" of the
  // line "mOverrideDisplayInfo=", or if there is none, of "mBaseDisplayInfo=".
  // A virtual display, such as the capture of another mirror, is left out.
  // Every other line is left out. The list has first the built-in screen, then
  // the displays with another device name, then the displays with none. Each
  // part is sorted by id.
  static std::vector<Display> parse(const std::string_view i_text);

  // The message of a line such as "[server] ERROR: Could not open video
  // stream". Nothing for any other.
  static std::optional<std::string> serverError(const std::string_view i_line);
};

}  // namespace iv::scrcpy
