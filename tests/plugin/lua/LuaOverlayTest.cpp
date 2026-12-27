// The overlays of the mirrors: shapes, onInput, captures and selections.
#include <catch2/catch_test_macros.hpp>
#include <string>

#include "LuaTestSupport.h"
#include "support/Required.h"

namespace iv::plugin {

using std::chrono::milliseconds;
using test::Calls;
using test::has;
using test::load;

namespace {

constexpr float SHORTEST = 10.0F;

PointerEvent at(const PointerKind i_kind, const float i_x, const float i_y) {
  return {i_kind, i_x, i_y, 0.0F};
}

}  // namespace

TEST_CASE("Overlay: each mirror has its global, and the old names are gone") {
  const auto loaded = load(
      "assert(overlay == nil)\nassert(mirrorOverlay == nil)\n"
      "assert(firstMirrorWindowsOverlay ~= nil)\n"
      "assert(secondMirrorWindowsOverlay ~= nil)\n"
      "assert(firstMirrorWindowsOverlay ~= secondMirrorWindowsOverlay)");
  CHECK(loaded->error().empty());
}

TEST_CASE(
    "Overlay: the shapes of each global go to the overlay of its mirror") {
  const auto loaded = load(R"(
    firstMirrorWindowsOverlay.rect(1, 2, 3, 4)
    secondMirrorWindowsOverlay.circle(5, 6, 7)
    secondMirrorWindowsOverlay.text(8, 9, "two")
  )");
  REQUIRE(loaded->error().empty());
  REQUIRE(loaded->scene.drawing(0U).shapes.size() == 1U);
  CHECK(loaded->scene.drawing(0U).shapes[0].kind == SHAPE_KIND_RECT);
  const auto& second = loaded->secondScene.drawing(0U).shapes;
  REQUIRE(second.size() == 2U);
  CHECK(second[0].kind == SHAPE_KIND_CIRCLE);
  CHECK(second[1].text == "two");
  // clear works on one mirror.
  const auto cleared = load(R"(
    firstMirrorWindowsOverlay.rect(1, 2, 3, 4)
    secondMirrorWindowsOverlay.rect(1, 2, 3, 4)
    secondMirrorWindowsOverlay.clear()
  )");
  CHECK(cleared->scene.drawing(0U).shapes.size() == 1U);
  CHECK(cleared->secondScene.drawing(0U).shapes.empty());
}

TEST_CASE("Overlay: each mirror calls the handlers of its global") {
  const auto loaded = load(R"(
    firstMirrorWindowsOverlay.onInput(function(e)
      adbDeviceChannel.shell("first " .. e.kind)
    end)
    secondMirrorWindowsOverlay.onInput(function(e)
      adbDeviceChannel.shell("second " .. e.kind)
    end)
    secondMirrorWindowsOverlay.onResize(function(w, h)
      adbDeviceChannel.shell("second size " .. w .. " " .. h)
    end)
  )");
  loaded->plugin->watch(MIRROR_SLOT_SECOND, at(POINTER_KIND_PRESS, 1.0F, 2.0F));
  loaded->plugin->watch(MIRROR_SLOT_FIRST, at(POINTER_KIND_MOVE, 1.0F, 2.0F));
  // The first global has no onResize.
  loaded->plugin->resized(MIRROR_SLOT_FIRST, {10U, 20U});
  loaded->plugin->resized(MIRROR_SLOT_SECOND, {30U, 40U});
  loaded->tick();
  CHECK(loaded->device.calls == Calls{"shell second press", "shell first move",
                                      "shell second size 30 40"});
}

TEST_CASE("Overlay: size and selections of the second global") {
  const auto loaded = load(R"(
    task.spawn(function()
      local w, h = secondMirrorWindowsOverlay.size()
      adbDeviceChannel.shell("size " .. tostring(w))
      local x, y = secondMirrorWindowsOverlay.selectPoint()
      adbDeviceChannel.shell("point " .. tostring(x) .. " " .. tostring(y))
    end)
  )");
  loaded->tick();
  // The second mirror does not run.
  CHECK(loaded->device.calls ==
        Calls{"shell size nil", "shell point nil no device"});
  const auto runs = load(R"(
    task.spawn(function()
      local w, h = secondMirrorWindowsOverlay.size()
      adbDeviceChannel.shell("size " .. w .. " " .. h)
      local x, y = secondMirrorWindowsOverlay.selectPoint()
      adbDeviceChannel.shell("point " .. x .. " " .. y)
    end)
  )");
  runs->device.secondReady = true;
  runs->tick();
  REQUIRE(runs->secondScene.capture().has_value());
  CHECK_FALSE(runs->scene.capture().has_value());
  runs->secondScene.pointer(at(POINTER_KIND_PRESS, 7.0F, 8.0F), SHORTEST);
  runs->secondScene.pointer(at(POINTER_KIND_RELEASE, 7.0F, 8.0F), SHORTEST);
  runs->tick();
  CHECK(runs->device.calls ==
        Calls{"shell size 1000 2000", "shell point 7.0 8.0"});
}

TEST_CASE("Overlay: the shapes of a plugin go to its slot") {
  const auto loaded = load(R"(
    firstMirrorWindowsOverlay.line(0, 0, 10, 20, { stroke = "accent", width = 2 })
    firstMirrorWindowsOverlay.rect(1, 2, 3, 4, { fill = "red", alpha = 0.5 })
    firstMirrorWindowsOverlay.circle(5, 6, 7)
    firstMirrorWindowsOverlay.text(8, 9, "hi", { size = "small" })
  )",
                           {}, 1U);
  REQUIRE(loaded->error().empty());
  const auto& shapes = loaded->scene.drawing(1U).shapes;
  REQUIRE(shapes.size() == 4U);
  CHECK(shapes[0].kind == SHAPE_KIND_LINE);
  CHECK(shapes[0].x2 == 10.0F);
  CHECK(shapes[0].y2 == 20.0F);
  CHECK(shapes[0].style.stroke == PAINT_COLOR_ACCENT);
  CHECK(shapes[0].style.width == 2.0F);
  CHECK(shapes[1].kind == SHAPE_KIND_RECT);
  CHECK(shapes[1].alpha == 0.5F);
  CHECK(shapes[1].style.fill == PAINT_COLOR_RED);
  CHECK(shapes[2].radius == 7.0F);
  CHECK(shapes[3].text == "hi");
  CHECK(shapes[3].style.size == TEXT_SIZE_SMALL);
  CHECK(loaded->scene.drawing(0U).shapes.empty());
}

TEST_CASE("Overlay: clear, setVisible and the limit of shapes") {
  const auto loaded = load(R"(
    firstMirrorWindowsOverlay.rect(0, 0, 1, 1)
    firstMirrorWindowsOverlay.setVisible(false)
  )");
  CHECK_FALSE(loaded->scene.drawing(0U).visible);
  CHECK(loaded->scene.drawing(0U).shapes.size() == 1U);
  const auto many = load(R"(
    firstMirrorWindowsOverlay.clear()
    for i = 1, 5000 do firstMirrorWindowsOverlay.circle(i, i, 1) end
  )");
  CHECK(has(many->error(), "at most 4096 shapes"));
  // The plugin stopped: its shapes went.
  CHECK(many->scene.drawing(0U).shapes.empty());
}

TEST_CASE("Overlay: a bad shape or style is an error") {
  for (const char* const code :
       {"firstMirrorWindowsOverlay.line(0, 0, 'x', 1)",
        "firstMirrorWindowsOverlay.rect(0, 0, 1, 1, { alpha = 2 })",
        "firstMirrorWindowsOverlay.circle(0, 0, 1, { glow = 1 })",
        "firstMirrorWindowsOverlay.text(0, 0, 5)",
        "firstMirrorWindowsOverlay.setVisible(1)",
        "firstMirrorWindowsOverlay.onInput(5)"}) {
    const auto loaded = load(code);
    CHECK_FALSE(loaded->error().empty());
  }
}

TEST_CASE("Overlay: size and pointer are in display pixels") {
  const auto loaded = load(R"(
    task.spawn(function()
      local w, h = firstMirrorWindowsOverlay.size()
      local x, y = firstMirrorWindowsOverlay.pointer()
      adbDeviceChannel.shell(w .. " " .. h .. " " .. tostring(x))
      task.sleep(0)
      x, y = firstMirrorWindowsOverlay.pointer()
      adbDeviceChannel.shell(x .. " " .. y)
    end)
  )");
  loaded->tick();
  loaded->scene.setMouse(at(POINTER_KIND_HOVER, 12.5F, 40.0F));
  loaded->tick();
  CHECK(loaded->device.calls ==
        Calls{"shell 1000 2000 nil", "shell 12.5 40.0"});
}

TEST_CASE("Overlay: onInput sees each event, as a call that is not a task") {
  const auto loaded = load(R"(
    firstMirrorWindowsOverlay.onInput(function(e)
      adbDeviceChannel.shell(e.kind .. " " .. e.x .. " " .. e.y .. " " .. tostring(e.steps))
    end)
  )");
  loaded->plugin->watch(MIRROR_SLOT_FIRST, at(POINTER_KIND_PRESS, 1.0F, 2.0F));
  loaded->plugin->watch(MIRROR_SLOT_FIRST,
                        {POINTER_KIND_WHEEL, 3.0F, 4.0F, -1.0F});
  CHECK(loaded->device.calls ==
        Calls{"shell press 1.0 2.0 nil", "shell wheel 3.0 4.0 -1.0"});
  const auto waits = load(R"(
    firstMirrorWindowsOverlay.onInput(function(e) task.sleep(1) end)
  )");
  waits->plugin->watch(MIRROR_SLOT_FIRST, at(POINTER_KIND_HOVER, 0.0F, 0.0F));
  CHECK(has(waits->error(), "task.sleep can wait only in a task"));
}

TEST_CASE("Overlay: onInput(nil) stops the watch") {
  const auto loaded = load(R"(
    firstMirrorWindowsOverlay.onInput(function(e) adbDeviceChannel.shell("seen") end)
    firstMirrorWindowsOverlay.onInput(nil)
  )");
  loaded->plugin->watch(MIRROR_SLOT_FIRST, at(POINTER_KIND_PRESS, 1.0F, 2.0F));
  CHECK(loaded->device.calls.empty());
}

TEST_CASE("Overlay: onResize starts a task with the size") {
  const auto loaded = load(R"(
    firstMirrorWindowsOverlay.onResize(function(w, h)
      task.sleep(1)
      adbDeviceChannel.shell("size " .. w .. " " .. h)
    end)
  )");
  loaded->plugin->resized(MIRROR_SLOT_FIRST, {1080U, 2400U});
  loaded->tick();
  loaded->clock.advance(milliseconds(1));
  loaded->tick();
  CHECK(loaded->device.calls == Calls{"shell size 1080 2400"});
}

TEST_CASE("Overlay: a capture reads the events that the device does not get") {
  const auto loaded = load(R"(
    task.spawn(function()
      local cap <close> = firstMirrorWindowsOverlay.capture()
      for i = 1, 3 do
        local e = cap:next()
        adbDeviceChannel.shell(e.kind .. " " .. e.x .. " " .. e.y)
      end
    end)
  )");
  loaded->tick();
  REQUIRE(loaded->scene.capture().has_value());
  CHECK(loaded->scene.pointer(at(POINTER_KIND_PRESS, 10.0F, 20.0F), SHORTEST));
  CHECK(loaded->scene.pointer(at(POINTER_KIND_MOVE, 30.0F, 40.0F), SHORTEST));
  loaded->tick();
  CHECK(
      loaded->scene.pointer(at(POINTER_KIND_RELEASE, 30.0F, 40.0F), SHORTEST));
  loaded->tick();
  CHECK(loaded->device.calls == Calls{"shell press 10.0 20.0",
                                      "shell move 30.0 40.0",
                                      "shell release 30.0 40.0"});
  // The task ended, and its <close> ended the capture.
  CHECK_FALSE(loaded->scene.capture().has_value());
  CHECK(loaded->error().empty());
}

TEST_CASE("Overlay: a capture that ends gives nil and the reason") {
  const auto loaded = load(R"(
    task.spawn(function()
      local cap = firstMirrorWindowsOverlay.capture()
      local e, why = cap:next()
      adbDeviceChannel.shell(tostring(e) .. " " .. why)
      cap:release()
      e, why = cap:next()
      adbDeviceChannel.shell("again " .. tostring(e) .. " " .. why)
    end)
  )");
  loaded->tick();
  loaded->scene.endCapture(CAPTURE_END_NO_DEVICE);
  loaded->tick();
  CHECK(loaded->device.calls ==
        Calls{"shell nil no device", "shell again nil no device"});
}

TEST_CASE("Overlay: a second capture is busy; none with no device or hidden") {
  const auto loaded = load(R"(
    task.spawn(function()
      local a = firstMirrorWindowsOverlay.capture()
      local b, why = firstMirrorWindowsOverlay.capture()
      adbDeviceChannel.shell(tostring(b) .. " " .. why)
      local p, pwhy = firstMirrorWindowsOverlay.selectPoint()
      adbDeviceChannel.shell(tostring(p) .. " " .. pwhy)
      a:release()
      task.sleep(0)
      local c, cwhy = firstMirrorWindowsOverlay.capture()
      adbDeviceChannel.shell(tostring(c) .. " " .. cwhy)
      task.sleep(0)
      local d, dwhy = firstMirrorWindowsOverlay.capture()
      adbDeviceChannel.shell(tostring(d) .. " " .. dwhy)
    end)
  )");
  loaded->tick();
  loaded->scene.setShown(false);
  loaded->tick();
  loaded->scene.setShown(true);
  loaded->tick(false);
  CHECK(loaded->device.calls == Calls{"shell nil busy", "shell nil busy",
                                      "shell nil cancelled",
                                      "shell nil no device"});
}

TEST_CASE("Overlay: the end of the task that made a capture ends it") {
  const auto loaded = load(R"(
    task.spawn(function()
      kept = firstMirrorWindowsOverlay.capture()
    end)
  )");
  loaded->tick();
  CHECK_FALSE(loaded->scene.capture().has_value());
}

TEST_CASE("Overlay: selectRegion gives the box of the drag") {
  const auto loaded = load(R"(
    task.spawn(function()
      local box = firstMirrorWindowsOverlay.selectRegion()
      adbDeviceChannel.shell(box.x .. " " .. box.y .. " " .. box.w .. " " .. box.h)
      local x, y = firstMirrorWindowsOverlay.selectPoint()
      adbDeviceChannel.shell(x .. " " .. y)
      local none, why = firstMirrorWindowsOverlay.selectRegion()
      adbDeviceChannel.shell(tostring(none) .. " " .. why)
    end)
  )");
  loaded->tick();
  REQUIRE(loaded->scene.capture().has_value());
  CHECK(testsupport::Required::of(loaded->scene.capture()).kind ==
        CAPTURE_KIND_REGION);
  loaded->scene.pointer(at(POINTER_KIND_PRESS, 100.0F, 200.0F), SHORTEST);
  loaded->scene.pointer(at(POINTER_KIND_RELEASE, 300.0F, 260.0F), SHORTEST);
  loaded->tick();
  loaded->scene.pointer(at(POINTER_KIND_PRESS, 7.0F, 8.0F), SHORTEST);
  loaded->scene.pointer(at(POINTER_KIND_RELEASE, 7.0F, 8.0F), SHORTEST);
  loaded->tick();
  // Esc, as the app gives it.
  loaded->scene.endCapture(CAPTURE_END_CANCELLED);
  loaded->tick();
  CHECK(loaded->device.calls == Calls{"shell 100.0 200.0 200.0 60.0",
                                      "shell 7.0 8.0", "shell nil cancelled"});
}

TEST_CASE("Overlay: a capture works only in a task") {
  const auto loaded = load("firstMirrorWindowsOverlay.capture()");
  CHECK(has(loaded->error(),
            "firstMirrorWindowsOverlay.capture can wait only in a task"));
}

}  // namespace iv::plugin
