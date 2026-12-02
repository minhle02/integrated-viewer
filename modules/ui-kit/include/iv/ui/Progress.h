#pragma once

#include "iv/ui/Look.h"

namespace iv::ui {

struct ProgressSpec {
  // How much is done, from 0 to 1.
  double done = 0.0;
  float width = 160.0F;
  // The space it takes, with the bar in the middle: that of what is beside it.
  float height = CONTROL_HEIGHT;
};

class Progress {
 public:
  // A thin bar, in the middle of the height given.
  static void draw(const ProgressSpec& i_spec, const Look& i_look);
};

}  // namespace iv::ui
