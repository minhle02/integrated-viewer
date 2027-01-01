#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

struct StripButton {
  std::string_view label = {};
  bool on = false;
  // Colors the label while on, such as a log level's.
  std::optional<MarkColor> mark = {};
  std::string_view tooltip = {};
};

struct ButtonStripSpec {
  const char* id = "strip";
  std::span<const StripButton> buttons = {};
};

// Narrow buttons that stay pressed, each by itself, joined without gaps: the
// log levels. For one choice of a few, see SegmentedControl.
class ButtonStrip {
 public:
  // How wide draw() is for this many buttons.
  static float width(uint32_t i_count);

  // The button clicked, which is to be switched.
  static std::optional<uint32_t> draw(const ButtonStripSpec& i_spec,
                                      const Look& i_look);
};

}  // namespace iv::ui
