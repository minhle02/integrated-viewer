// The overlay of plugin API 2: shapes, overlay.onInput, captures and
// selections.
#include <catch2/catch_test_macros.hpp>
#include <string>

#include "LuaTestSupport.h"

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

TEST_CASE("Overlay: API 1 has no overlay") {
  const auto loaded = load("assert(overlay == nil)", 1U);
  CHECK(loaded->error().empty());
}

TEST_CASE("Overlay: the shapes of a plugin go to its slot") {
  const auto loaded = load(R"(
    overlay.line(0, 0, 10, 20, { stroke = "accent", width = 2 })
    overlay.rect(1, 2, 3, 4, { fill = "red", alpha = 0.5 })
    overlay.circle(5, 6, 7)
    overlay.text(8, 9, "hi", { size = "small" })
  )",
                           2U, {}, 1U);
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
    overlay.rect(0, 0, 1, 1)
    overlay.setVisible(false)
  )");
  CHECK_FALSE(loaded->scene.drawing(0U).visible);
  CHECK(loaded->scene.drawing(0U).shapes.size() == 1U);
  const auto many = load(R"(
    overlay.clear()
    for i = 1, 5000 do overlay.circle(i, i, 1) end
  )");
  CHECK(has(many->error(), "at most 4096 shapes"));
  // The plugin stopped: its shapes went.
  CHECK(many->scene.drawing(0U).shapes.empty());
}

TEST_CASE("Overlay: a bad shape or style is an error") {
  for (const char* const code :
       {"overlay.line(0, 0, 'x', 1)", "overlay.rect(0, 0, 1, 1, { alpha = 2 })",
        "overlay.circle(0, 0, 1, { glow = 1 })", "overlay.text(0, 0, 5)",
        "overlay.setVisible(1)", "overlay.onInput(5)"}) {
    const auto loaded = load(code);
    CHECK_FALSE(loaded->error().empty());
  }
}

TEST_CASE("Overlay: size and pointer are in display pixels") {
  const auto loaded = load(R"(
    task.spawn(function()
      local w, h = overlay.size()
      local x, y = overlay.pointer()
      dev.shell(w .. " " .. h .. " " .. tostring(x))
      task.sleep(0)
      x, y = overlay.pointer()
      dev.shell(x .. " " .. y)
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
    overlay.onInput(function(e)
      dev.shell(e.kind .. " " .. e.x .. " " .. e.y .. " " .. tostring(e.steps))
    end)
  )");
  loaded->plugin->watch(at(POINTER_KIND_PRESS, 1.0F, 2.0F), loaded->device);
  loaded->plugin->watch({POINTER_KIND_WHEEL, 3.0F, 4.0F, -1.0F},
                        loaded->device);
  CHECK(loaded->device.calls ==
        Calls{"shell press 1.0 2.0 nil", "shell wheel 3.0 4.0 -1.0"});
  const auto waits = load(R"(
    overlay.onInput(function(e) task.sleep(1) end)
  )");
  waits->plugin->watch(at(POINTER_KIND_HOVER, 0.0F, 0.0F), waits->device);
  CHECK(has(waits->error(), "task.sleep can wait only in a task"));
}

TEST_CASE("Overlay: onInput(nil) stops the watch") {
  const auto loaded = load(R"(
    overlay.onInput(function(e) dev.shell("seen") end)
    overlay.onInput(nil)
  )");
  loaded->plugin->watch(at(POINTER_KIND_PRESS, 1.0F, 2.0F), loaded->device);
  CHECK(loaded->device.calls.empty());
}

TEST_CASE("Overlay: onResize starts a task with the size") {
  const auto loaded = load(R"(
    overlay.onResize(function(w, h)
      task.sleep(1)
      dev.shell("size " .. w .. " " .. h)
    end)
  )");
  loaded->plugin->resized({1080U, 2400U});
  loaded->tick();
  loaded->clock.advance(milliseconds(1));
  loaded->tick();
  CHECK(loaded->device.calls == Calls{"shell size 1080 2400"});
}

TEST_CASE("Overlay: a capture reads the events that the device does not get") {
  const auto loaded = load(R"(
    task.spawn(function()
      local cap <close> = overlay.capture()
      for i = 1, 3 do
        local e = cap:next()
        dev.shell(e.kind .. " " .. e.x .. " " .. e.y)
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
      local cap = overlay.capture()
      local e, why = cap:next()
      dev.shell(tostring(e) .. " " .. why)
      cap:release()
      e, why = cap:next()
      dev.shell("again " .. tostring(e) .. " " .. why)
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
      local a = overlay.capture()
      local b, why = overlay.capture()
      dev.shell(tostring(b) .. " " .. why)
      local p, pwhy = overlay.selectPoint()
      dev.shell(tostring(p) .. " " .. pwhy)
      a:release()
      task.sleep(0)
      local c, cwhy = overlay.capture()
      dev.shell(tostring(c) .. " " .. cwhy)
      task.sleep(0)
      local d, dwhy = overlay.capture()
      dev.shell(tostring(d) .. " " .. dwhy)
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
      kept = overlay.capture()
    end)
  )");
  loaded->tick();
  CHECK_FALSE(loaded->scene.capture().has_value());
}

TEST_CASE("Overlay: selectRegion gives the box of the drag") {
  const auto loaded = load(R"(
    task.spawn(function()
      local box = overlay.selectRegion()
      dev.shell(box.x .. " " .. box.y .. " " .. box.w .. " " .. box.h)
      local x, y = overlay.selectPoint()
      dev.shell(x .. " " .. y)
      local none, why = overlay.selectRegion()
      dev.shell(tostring(none) .. " " .. why)
    end)
  )");
  loaded->tick();
  REQUIRE(loaded->scene.capture().has_value());
  CHECK(loaded->scene.capture()->kind == CAPTURE_KIND_REGION);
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
  const auto loaded = load("overlay.capture()");
  CHECK(has(loaded->error(), "overlay.capture can wait only in a task"));
}

}  // namespace iv::plugin
