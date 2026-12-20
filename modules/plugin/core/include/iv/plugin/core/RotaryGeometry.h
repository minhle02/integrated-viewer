#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "iv/plugin/core/Action.h"
#include "iv/plugin/core/Geometry.h"

namespace iv::plugin {

enum RotaryPartKind : uint8_t {
  ROTARY_PART_KIND_CENTER = 0,
  ROTARY_PART_KIND_RING_COUNTER_CLOCKWISE,
  ROTARY_PART_KIND_RING_CLOCKWISE,
  ROTARY_PART_KIND_NUDGE,
  ROTARY_PART_KIND_MAX,
};

struct RotaryPart {
  RotaryPartKind kind = ROTARY_PART_KIND_CENTER;
  Direction direction = DIRECTION_UP;  // of a nudge only

  bool operator==(const RotaryPart&) const = default;
};

// The radii, as parts of the radius R of the knob.
constexpr float ROTARY_CENTER_RADIUS = 0.3F;
constexpr float ROTARY_RING_RADIUS = 0.62F;

// Where the parts of a rotary control are.
class RotaryGeometry {
 public:
  // The part at i_point, which is from the center of the knob, in the same unit
  // as i_radius (R). Nothing outside the knob. A point on a border is in one of
  // the two parts, as the rounding of the numbers has it. A click on the ring
  // is on its left half (counter-clockwise) or its right half (clockwise), and
  // the middle line belongs to the right half.
  static std::optional<RotaryPart> partAt(uint32_t i_nudges, float i_radius,
                                          const Point& i_point);

  // The direction of nudge number i_index (from 0, clockwise from the top).
  static Direction directionOf(uint32_t i_nudges, uint32_t i_index);

  // The name of a direction, as a plugin writes it: "up-right".
  static const char* nameOf(Direction i_direction);
  static std::optional<Direction> directionNamed(std::string_view i_name);
};

}  // namespace iv::plugin
