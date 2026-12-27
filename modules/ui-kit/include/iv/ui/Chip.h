#pragma once

#include <cstdint>
#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

enum ChipTone : uint8_t {
  CHIP_TONE_PLAIN = 0,  // nothing to note yet
  CHIP_TONE_ON,         // the colors of a toggle button that is on
  CHIP_TONE_WRONG,      // the text and the border are red
  CHIP_TONE_MAX,
};

struct ChipSpec {
  std::string_view text = {};
  ChipTone tone = CHIP_TONE_PLAIN;
};

// A short state in a rounded frame, such as "Remote ADB: On". It takes no
// input.
class Chip {
 public:
  // At the cursor, in the middle of a row of a control's height.
  static void draw(const ChipSpec& i_spec, const Look& i_look);

  static float width(const ChipSpec& i_spec, const Look& i_look);
};

}  // namespace iv::ui
