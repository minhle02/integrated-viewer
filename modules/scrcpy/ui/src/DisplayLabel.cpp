#include "iv/scrcpy/ui/DisplayLabel.h"

#include <cstdint>
#include <format>

namespace iv::scrcpy {

std::string DisplayLabel::of(const Display& i_display) {
  if (i_display.width == 0U || i_display.height == 0U) {
    return std::format("Display {}", i_display.id);
  }
  return std::format("Display {} ({}x{})", i_display.id, i_display.width,
                     i_display.height);
}

std::string DisplayLabel::ofMirror(const MirrorState& i_state) {
  if (!i_state.displayId.has_value()) {
    return {};
  }
  const uint32_t id = i_state.displayId.value_or(0U);
  for (const Display& display : i_state.displays) {
    if (display.id == id && display.device.has_value()) {
      return std::format("{} (Display {})", display.device.value_or(""), id);
    }
  }
  return std::format("Display {}", id);
}

}  // namespace iv::scrcpy
