#include "iv/plugin/core/RotaryGeometry.h"

#include <array>
#include <cmath>
#include <numbers>

namespace iv::plugin {
namespace {

constexpr auto NAMES =
    std::to_array<const char*>({"up", "up-right", "right", "down-right", "down",
                                "down-left", "left", "up-left"});
static_assert(NAMES.size() == DIRECTION_MAX);

constexpr float TURN = 2.0F * std::numbers::pi_v<float>;

}  // namespace

std::optional<RotaryPart> RotaryGeometry::partAt(const uint32_t i_nudges,
                                                 const float i_radius,
                                                 const Point& i_point) {
  const float distance = std::hypot(i_point.x, i_point.y);
  if (distance > i_radius) {
    return std::nullopt;
  }
  if (distance < ROTARY_CENTER_RADIUS * i_radius) {
    return RotaryPart{ROTARY_PART_KIND_CENTER, DIRECTION_UP};
  }
  if (distance < ROTARY_RING_RADIUS * i_radius) {
    return RotaryPart{i_point.x < 0.0F ? ROTARY_PART_KIND_RING_COUNTER_CLOCKWISE
                                       : ROTARY_PART_KIND_RING_CLOCKWISE,
                      DIRECTION_UP};
  }
  // The angle from the top, clockwise: 0 to a turn.
  float angle = std::atan2(i_point.x, -i_point.y);
  if (angle < 0.0F) {
    angle += TURN;
  }
  const uint32_t count = i_nudges == 4U ? 4U : 8U;
  const float step = TURN / static_cast<float>(count);
  // A sector is centered on its direction, so the first starts half a step
  // before the top.
  const auto index =
      static_cast<uint32_t>(std::floor((angle + step / 2.0F) / step)) % count;
  return RotaryPart{ROTARY_PART_KIND_NUDGE, directionOf(count, index)};
}

Direction RotaryGeometry::directionOf(const uint32_t i_nudges,
                                      const uint32_t i_index) {
  const uint32_t each = i_nudges == 4U ? 2U : 1U;
  return static_cast<Direction>((i_index * each) % DIRECTION_MAX);
}

const char* RotaryGeometry::nameOf(const Direction i_direction) {
  return i_direction < DIRECTION_MAX ? NAMES.at(i_direction) : "";
}

std::optional<Direction> RotaryGeometry::directionNamed(
    const std::string_view i_name) {
  for (size_t index = 0U; index < NAMES.size(); ++index) {
    if (i_name == NAMES.at(index)) {
      return static_cast<Direction>(index);
    }
  }
  return std::nullopt;
}

}  // namespace iv::plugin
