#include <catch2/catch_test_macros.hpp>

#include "iv/plugin/core/OverlayScene.h"
#include "support/Required.h"

namespace iv::plugin {
namespace {

PointerEvent at(const PointerKind i_kind, const float i_x, const float i_y) {
  return {i_kind, i_x, i_y, 0.0F};
}

Shape dot(const float i_x) {
  Shape shape;
  shape.kind = SHAPE_KIND_CIRCLE;
  shape.x = i_x;
  shape.radius = 1.0F;
  return shape;
}

constexpr float SHORTEST = 10.0F;

}  // namespace

TEST_CASE("OverlayScene: each slot keeps its own shapes") {
  OverlayScene scene;
  scene.resize(2U);
  const uint64_t first = scene.version();
  CHECK(scene.add(0U, dot(1.0F)));
  CHECK(scene.add(1U, dot(2.0F)));
  CHECK(scene.version() != first);
  scene.clear(0U);
  CHECK(scene.drawing(0U).shapes.empty());
  REQUIRE(scene.drawing(1U).shapes.size() == 1U);
  CHECK(scene.drawing(1U).shapes[0].x == 2.0F);
  scene.clearAll();
  CHECK(scene.drawing(1U).shapes.empty());
}

TEST_CASE("OverlayScene: a slot has at most MOST_SHAPES") {
  OverlayScene scene;
  scene.resize(1U);
  for (size_t index = 0U; index < OverlayScene::MOST_SHAPES; ++index) {
    REQUIRE(scene.add(0U, dot(0.0F)));
  }
  CHECK_FALSE(scene.add(0U, dot(0.0F)));
}

TEST_CASE("OverlayScene: with no capture, the input goes to the device") {
  OverlayScene scene;
  CHECK_FALSE(scene.pointer(at(POINTER_KIND_PRESS, 1.0F, 1.0F), SHORTEST));
  CHECK_FALSE(scene.pointer(at(POINTER_KIND_MOVE, 2.0F, 1.0F), SHORTEST));
  CHECK_FALSE(scene.pointer(at(POINTER_KIND_RELEASE, 2.0F, 1.0F), SHORTEST));
  CHECK_FALSE(scene.pointer(at(POINTER_KIND_HOVER, 2.0F, 1.0F), SHORTEST));
}

TEST_CASE("OverlayScene: one capture at a time takes the events, in order") {
  OverlayScene scene;
  const auto id = scene.startCapture(0U, 7U, CAPTURE_KIND_EVENTS);
  REQUIRE(id.has_value());
  CHECK_FALSE(scene.startCapture(1U, 8U, CAPTURE_KIND_REGION).has_value());
  CHECK(scene.pointer(at(POINTER_KIND_PRESS, 1.0F, 1.0F), SHORTEST));
  CHECK(scene.pointer(at(POINTER_KIND_MOVE, 2.0F, 1.0F), SHORTEST));
  // The moves that wait join into one.
  CHECK(scene.pointer(at(POINTER_KIND_MOVE, 3.0F, 1.0F), SHORTEST));
  CHECK(scene.pointer(at(POINTER_KIND_RELEASE, 3.0F, 1.0F), SHORTEST));
  CHECK(scene.pointer({POINTER_KIND_WHEEL, 3.0F, 1.0F, 2.0F}, SHORTEST));
  CHECK(scene.takeEvent(testsupport::Required::of(id)) ==
        at(POINTER_KIND_PRESS, 1.0F, 1.0F));
  CHECK(scene.takeEvent(testsupport::Required::of(id)) ==
        at(POINTER_KIND_MOVE, 3.0F, 1.0F));
  CHECK(scene.takeEvent(testsupport::Required::of(id)) ==
        at(POINTER_KIND_RELEASE, 3.0F, 1.0F));
  CHECK(
      testsupport::Required::of(scene.takeEvent(testsupport::Required::of(id)))
          .steps == 2.0F);
  CHECK_FALSE(scene.takeEvent(testsupport::Required::of(id)).has_value());
  scene.release(testsupport::Required::of(id));
  CHECK_FALSE(scene.capture().has_value());
  REQUIRE(scene.result(testsupport::Required::of(id)).has_value());
  CHECK(testsupport::Required::of(scene.result(testsupport::Required::of(id)))
            .end == CAPTURE_END_CANCELLED);
  scene.forget(testsupport::Required::of(id));
  CHECK_FALSE(scene.result(testsupport::Required::of(id)).has_value());
}

TEST_CASE("OverlayScene: a full queue drops the oldest move, never a press") {
  OverlayScene scene;
  const auto id = scene.startCapture(0U, 1U, CAPTURE_KIND_EVENTS);
  REQUIRE(id.has_value());
  scene.pointer(at(POINTER_KIND_HOVER, 0.0F, 0.0F), SHORTEST);
  for (size_t index = 1U; index < OverlayScene::MOST_EVENTS; ++index) {
    const auto kind =
        index % 2U == 1U ? POINTER_KIND_PRESS : POINTER_KIND_RELEASE;
    scene.pointer(at(kind, static_cast<float>(index), 0.0F), SHORTEST);
  }
  scene.pointer(at(POINTER_KIND_PRESS, 999.0F, 0.0F), SHORTEST);
  // The hover went; the first press is first now, and the last one is kept.
  CHECK(scene.takeEvent(testsupport::Required::of(id)) ==
        at(POINTER_KIND_PRESS, 1.0F, 0.0F));
  size_t count = 1U;
  PointerEvent last;
  while (const auto event = scene.takeEvent(testsupport::Required::of(id))) {
    last = *event;
    ++count;
  }
  CHECK(count == OverlayScene::MOST_EVENTS);
  CHECK(last == at(POINTER_KIND_PRESS, 999.0F, 0.0F));
}

TEST_CASE("OverlayScene: a gesture keeps the answer of its press") {
  OverlayScene scene;
  // A capture that starts while the button is down takes the next press.
  CHECK_FALSE(scene.pointer(at(POINTER_KIND_PRESS, 1.0F, 1.0F), SHORTEST));
  const auto id = scene.startCapture(0U, 1U, CAPTURE_KIND_EVENTS);
  REQUIRE(id.has_value());
  CHECK_FALSE(scene.pointer(at(POINTER_KIND_MOVE, 2.0F, 1.0F), SHORTEST));
  CHECK_FALSE(scene.pointer(at(POINTER_KIND_RELEASE, 2.0F, 1.0F), SHORTEST));
  CHECK_FALSE(scene.hasEvent(testsupport::Required::of(id)));
  CHECK(scene.pointer(at(POINTER_KIND_PRESS, 3.0F, 1.0F), SHORTEST));
  // A capture that ends during a gesture drops the rest of it.
  scene.release(testsupport::Required::of(id));
  CHECK(scene.pointer(at(POINTER_KIND_MOVE, 4.0F, 1.0F), SHORTEST));
  CHECK(scene.pointer(at(POINTER_KIND_RELEASE, 4.0F, 1.0F), SHORTEST));
  CHECK_FALSE(scene.pointer(at(POINTER_KIND_PRESS, 5.0F, 1.0F), SHORTEST));
}

TEST_CASE("OverlayScene: a region is a drag, and a short drag is a click") {
  OverlayScene scene;
  const auto id = scene.startCapture(0U, 1U, CAPTURE_KIND_REGION);
  REQUIRE(id.has_value());
  scene.pointer(at(POINTER_KIND_PRESS, 100.0F, 100.0F), SHORTEST);
  scene.pointer(at(POINTER_KIND_MOVE, 105.0F, 103.0F), SHORTEST);
  CHECK_FALSE(scene.selection().has_value());
  scene.pointer(at(POINTER_KIND_RELEASE, 105.0F, 103.0F), SHORTEST);
  CHECK(scene.capture().has_value());  // a click: it waits for a drag
  scene.pointer(at(POINTER_KIND_PRESS, 300.0F, 400.0F), SHORTEST);
  scene.pointer(at(POINTER_KIND_MOVE, 200.0F, 450.0F), SHORTEST);
  CHECK(scene.selection() == SelectionBox{200.0F, 400.0F, 100.0F, 50.0F});
  CHECK(scene.pointer(at(POINTER_KIND_RELEASE, 100.0F, 500.0F), SHORTEST));
  CHECK_FALSE(scene.capture().has_value());
  CHECK_FALSE(scene.selection().has_value());
  REQUIRE(scene.result(testsupport::Required::of(id)).has_value());
  CHECK(testsupport::Required::of(scene.result(testsupport::Required::of(id)))
            .end == CAPTURE_END_SELECTED);
  CHECK(testsupport::Required::of(scene.result(testsupport::Required::of(id)))
            .box == SelectionBox{100.0F, 400.0F, 200.0F, 100.0F});
}

TEST_CASE("OverlayScene: a point is where the press is let go") {
  OverlayScene scene;
  const auto id = scene.startCapture(0U, 1U, CAPTURE_KIND_POINT);
  REQUIRE(id.has_value());
  scene.pointer(at(POINTER_KIND_PRESS, 10.0F, 10.0F), SHORTEST);
  scene.pointer(at(POINTER_KIND_RELEASE, 12.0F, 11.0F), SHORTEST);
  REQUIRE(scene.result(testsupport::Required::of(id)).has_value());
  CHECK(testsupport::Required::of(scene.result(testsupport::Required::of(id)))
            .box == SelectionBox{12.0F, 11.0F, 0.0F, 0.0F});
}

TEST_CASE("OverlayScene: a hidden overlay ends the capture and takes nothing") {
  OverlayScene scene;
  const auto id = scene.startCapture(0U, 1U, CAPTURE_KIND_EVENTS);
  REQUIRE(id.has_value());
  scene.setShown(false);
  CHECK_FALSE(scene.capture().has_value());
  CHECK(testsupport::Required::of(scene.result(testsupport::Required::of(id)))
            .end == CAPTURE_END_CANCELLED);
  CHECK_FALSE(scene.pointer(at(POINTER_KIND_HOVER, 1.0F, 1.0F), SHORTEST));
}

TEST_CASE("OverlayScene: the end of the task or of the slot ends its capture") {
  OverlayScene scene;
  scene.resize(2U);
  auto id = scene.startCapture(1U, 5U, CAPTURE_KIND_EVENTS);
  scene.endCaptureOfTask(1U, 6U);
  CHECK(scene.capture().has_value());
  scene.endCaptureOfTask(0U, 5U);
  CHECK(scene.capture().has_value());
  scene.endCaptureOfTask(1U, 5U);
  CHECK_FALSE(scene.capture().has_value());
  id = scene.startCapture(1U, 9U, CAPTURE_KIND_REGION);
  REQUIRE(id.has_value());
  scene.add(1U, dot(1.0F));
  scene.dropSlot(1U);
  CHECK_FALSE(scene.capture().has_value());
  CHECK_FALSE(scene.result(testsupport::Required::of(id)).has_value());
  CHECK(scene.drawing(1U).shapes.empty());
}

}  // namespace iv::plugin
