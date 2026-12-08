#pragma once

#include <cstdint>

namespace iv::ui {

// How often to draw while a text field has the cursor, so that it blinks.
constexpr int32_t BLINK_WAIT_MS = 250;

// How long after the window changes display, and again after that, to draw
// once more.
constexpr int32_t RESCALE_WAIT_MS = 150;
constexpr uint32_t RESCALE_REDRAWS = 2U;

}  // namespace iv::ui
