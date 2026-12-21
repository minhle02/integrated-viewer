#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "iv/plugin/core/Component.h"
#include "iv/plugin/core/Geometry.h"

namespace iv::plugin {

// The parts of a slider, in its rectangle. The value is the first line. Under
// it: a button, the track, a button.
struct SliderParts {
  Rect value;
  Rect less;
  Rect more;
  Rect track;  // the area that takes the drag, as high as the buttons
  float thumbRadius = 0.0F;
  // The thumb's center is from first to last, on the line that is in the middle
  // of the track.
  float first = 0.0F;
  float last = 0.0F;
  float line = 0.0F;
};

constexpr float SLIDER_VALUE_HEIGHT = 16.0F;
constexpr float SLIDER_ROW_HEIGHT = 28.0F;
constexpr float SLIDER_GAP = 6.0F;
constexpr float SLIDER_THUMB_RADIUS = 7.0F;

// What a slider does with a number, and where its parts are. No Lua, no Dear
// ImGui.
class SliderGeometry {
 public:
  // Why min, max and step are not allowed, if they are not: min is less than
  // max, and step is more than 0 and at most max - min. All are finite.
  static std::optional<std::string> check(double i_min, double i_max,
                                          double i_step);

  // A slider at its minimum. The arguments must pass check.
  static Slider make(double i_min, double i_max, double i_step);

  // The value that fits i_raw: kept from min to max, and moved to the nearest
  // of min, min + step, min + 2 * step, ... and max. A number that is not a
  // number gives min.
  static double snap(const Slider& i_slider, double i_raw);

  // The value one step from i_current. i_direction is 1 (up) or -1 (down).
  // Stops at min and max, and goes to max from the last step below it.
  static double stepped(const Slider& i_slider, double i_current,
                        int32_t i_direction);

  // The value at a fraction, from 0 (min) to 1 (max): the one that fits.
  static double valueAt(const Slider& i_slider, double i_fraction);

  // From 0 (min) to 1 (max).
  static double fractionOf(const Slider& i_slider, double i_value);

  // The text of a value: whole numbers have no point, others have the digits
  // of the slider.
  static std::string text(const Slider& i_slider, double i_value);

  static SliderParts partsOf(const Rect& i_rect);

  // The fraction that a point at i_x is at, kept from 0 to 1.
  static double fractionAtX(const SliderParts& i_parts, float i_x);
  // The x of the thumb's center for a fraction.
  static float thumbX(const SliderParts& i_parts, double i_fraction);
};

}  // namespace iv::plugin
