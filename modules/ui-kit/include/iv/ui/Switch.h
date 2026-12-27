#pragma once

#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

struct SwitchSpec {
  const char* id = "switch";
  // May be empty, for a switch alone. It is at the right of the switch.
  std::string_view label = {};
  bool on = false;
  std::string_view tooltip = {};
};

// A switch that turns a thing on or off, such as a plugin: a track with a knob
// at the right while on.
class Switch {
 public:
  static constexpr float TRACK_WIDTH = 28.0F;
  static constexpr float TRACK_HEIGHT = 16.0F;

  // Whether it was clicked, and so is to be switched.
  static bool draw(const SwitchSpec& i_spec, const Look& i_look);
};

}  // namespace iv::ui
