#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <numbers>

#include "iv/plugin/core/RotaryGeometry.h"
#include "support/Required.h"

namespace iv::plugin {
namespace {

constexpr float R = 100.0F;

// A point at a distance from the center, at an angle from the top, clockwise.
Point at(const float i_distance, const float i_degrees) {
  const float radians = i_degrees * std::numbers::pi_v<float> / 180.0F;
  return {i_distance * std::sin(radians), -i_distance * std::cos(radians)};
}

}  // namespace

TEST_CASE("RotaryGeometry: the center, the ring and the nudges are rings") {
  CHECK(testsupport::Required::of(RotaryGeometry::partAt(8U, R, {0.0F, 0.0F}))
            .kind == ROTARY_PART_KIND_CENTER);
  CHECK(
      testsupport::Required::of(RotaryGeometry::partAt(8U, R, at(29.0F, 10.0F)))
          .kind == ROTARY_PART_KIND_CENTER);
  CHECK(
      testsupport::Required::of(RotaryGeometry::partAt(8U, R, at(31.0F, 10.0F)))
          .kind != ROTARY_PART_KIND_CENTER);
  CHECK(testsupport::Required::of(
            RotaryGeometry::partAt(8U, R, at(61.0F, 100.0F)))
            .kind == ROTARY_PART_KIND_RING_CLOCKWISE);
  CHECK(testsupport::Required::of(
            RotaryGeometry::partAt(8U, R, at(63.0F, 100.0F)))
            .kind == ROTARY_PART_KIND_NUDGE);
  CHECK(testsupport::Required::of(
            RotaryGeometry::partAt(8U, R, at(99.0F, 100.0F)))
            .kind == ROTARY_PART_KIND_NUDGE);
  CHECK_FALSE(RotaryGeometry::partAt(8U, R, at(101.0F, 100.0F)).has_value());
}

TEST_CASE("RotaryGeometry: just across a border is the part outside") {
  CHECK(testsupport::Required::of(RotaryGeometry::partAt(8U, R, {29.99F, 0.0F}))
            .kind == ROTARY_PART_KIND_CENTER);
  CHECK(testsupport::Required::of(RotaryGeometry::partAt(8U, R, {30.01F, 0.0F}))
            .kind == ROTARY_PART_KIND_RING_CLOCKWISE);
  CHECK(testsupport::Required::of(RotaryGeometry::partAt(8U, R, {61.99F, 0.0F}))
            .kind == ROTARY_PART_KIND_RING_CLOCKWISE);
  CHECK(testsupport::Required::of(RotaryGeometry::partAt(8U, R, {62.01F, 0.0F}))
            .kind == ROTARY_PART_KIND_NUDGE);
  CHECK(testsupport::Required::of(RotaryGeometry::partAt(8U, R, {100.0F, 0.0F}))
            .kind == ROTARY_PART_KIND_NUDGE);
}

TEST_CASE("RotaryGeometry: the ring turns by the half that is clicked") {
  CHECK(testsupport::Required::of(RotaryGeometry::partAt(8U, R, {-45.0F, 0.0F}))
            .kind == ROTARY_PART_KIND_RING_COUNTER_CLOCKWISE);
  CHECK(testsupport::Required::of(RotaryGeometry::partAt(8U, R, {45.0F, 0.0F}))
            .kind == ROTARY_PART_KIND_RING_CLOCKWISE);
  CHECK(
      testsupport::Required::of(RotaryGeometry::partAt(8U, R, {-0.01F, -45.0F}))
          .kind == ROTARY_PART_KIND_RING_COUNTER_CLOCKWISE);
  // The middle line is the right half.
  CHECK(testsupport::Required::of(RotaryGeometry::partAt(8U, R, {0.0F, -45.0F}))
            .kind == ROTARY_PART_KIND_RING_CLOCKWISE);
  CHECK(testsupport::Required::of(RotaryGeometry::partAt(8U, R, {0.0F, 45.0F}))
            .kind == ROTARY_PART_KIND_RING_CLOCKWISE);
}

TEST_CASE(
    "RotaryGeometry: 8 nudges are 45 degrees each, centered on a direction") {
  const Direction expected[] = {DIRECTION_UP,    DIRECTION_UP_RIGHT,
                                DIRECTION_RIGHT, DIRECTION_DOWN_RIGHT,
                                DIRECTION_DOWN,  DIRECTION_DOWN_LEFT,
                                DIRECTION_LEFT,  DIRECTION_UP_LEFT};
  for (uint32_t index = 0U; index < 8U; ++index) {
    const float degrees = 45.0F * static_cast<float>(index);
    for (const float offset : {-22.0F, 0.0F, 22.0F}) {
      const auto part =
          RotaryGeometry::partAt(8U, R, at(80.0F, degrees + offset));
      REQUIRE(part.has_value());
      CHECK(testsupport::Required::of(part).kind == ROTARY_PART_KIND_NUDGE);
      CHECK(testsupport::Required::of(part).direction == expected[index]);
    }
  }
}

TEST_CASE("RotaryGeometry: the border of two sectors goes to the next one") {
  CHECK(
      testsupport::Required::of(RotaryGeometry::partAt(8U, R, at(80.0F, 22.6F)))
          .direction == DIRECTION_UP_RIGHT);
  CHECK(
      testsupport::Required::of(RotaryGeometry::partAt(8U, R, at(80.0F, 22.4F)))
          .direction == DIRECTION_UP);
  CHECK(testsupport::Required::of(
            RotaryGeometry::partAt(8U, R, at(80.0F, 337.6F)))
            .direction == DIRECTION_UP);
  CHECK(testsupport::Required::of(
            RotaryGeometry::partAt(8U, R, at(80.0F, 337.4F)))
            .direction == DIRECTION_UP_LEFT);
}

TEST_CASE("RotaryGeometry: 4 nudges are 90 degrees each") {
  const Direction expected[] = {DIRECTION_UP, DIRECTION_RIGHT, DIRECTION_DOWN,
                                DIRECTION_LEFT};
  for (uint32_t index = 0U; index < 4U; ++index) {
    const float degrees = 90.0F * static_cast<float>(index);
    for (const float offset : {-44.0F, 0.0F, 44.0F}) {
      CHECK(testsupport::Required::of(
                RotaryGeometry::partAt(4U, R, at(80.0F, degrees + offset)))
                .direction == expected[index]);
    }
  }
  CHECK(
      testsupport::Required::of(RotaryGeometry::partAt(4U, R, at(80.0F, 46.0F)))
          .direction == DIRECTION_RIGHT);
  CHECK(
      testsupport::Required::of(RotaryGeometry::partAt(4U, R, at(80.0F, 44.0F)))
          .direction == DIRECTION_UP);
}

TEST_CASE("RotaryGeometry: directions have the names a plugin writes") {
  CHECK(std::string(RotaryGeometry::nameOf(DIRECTION_DOWN_LEFT)) ==
        "down-left");
  CHECK(RotaryGeometry::directionNamed("up-right") == DIRECTION_UP_RIGHT);
  CHECK_FALSE(RotaryGeometry::directionNamed("north").has_value());
}

}  // namespace iv::plugin
