// What the overlay draws, as the list of commands that the web's painter sends
// to the page. The desktop's painter draws the same calls with Dear ImGui.

#include <imgui.h>

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "iv/plugin/core/OverlayScene.h"
#include "iv/plugin/ui/OverlayPainter.h"
#include "iv/ui/Theme.h"

namespace iv::plugin {
namespace {

// A display of 1000 x 2000 pixels, in a picture of 200 x 400 UI units: one UI
// unit is 5 pixels.
constexpr Rect PICTURE{100.0F, 50.0F, 200.0F, 400.0F};
constexpr ScreenInfo DISPLAY{1000U, 2000U};
constexpr float SHORTEST = 4.0F;

double code(const OverlayCommand i_command) {
  return static_cast<double>(i_command);
}

double packed(const ui::ColorToken i_token) {
  return ui::Theme::packed(
      ui::Theme::color(ui::THEME_ID_GRAPHITE_DARK, i_token));
}

ui::Look look() {
  ui::Look result;
  result.fonts.text.size = 14.0F;
  result.fonts.header.size = 12.0F;
  return result;
}

Shape shape(const ShapeKind i_kind, const float i_x, const float i_y) {
  Shape result;
  result.kind = i_kind;
  result.x = i_x;
  result.y = i_y;
  return result;
}

// Dear ImGui is needed only for the cursor, which a selection hides.
struct Context {
  Context() { ImGui::CreateContext(); }
  ~Context() { ImGui::DestroyContext(); }
  Context(const Context&) = delete;
  Context& operator=(const Context&) = delete;
};

// What the commands hold. A canvas cannot be copied.
struct Painted {
  std::vector<double> numbers;
  std::vector<std::string> texts;
};

Painted paint(const OverlayScene& i_scene,
              const std::optional<Point>& i_mouse = std::nullopt) {
  OverlayCommands commands;
  commands.begin(PICTURE);
  paintOverlay(commands, {PICTURE, DISPLAY, i_mouse}, i_scene, look());
  return {commands.numbers(), commands.texts()};
}

}  // namespace

TEST_CASE("Overlay paint: shapes go from display pixels to the picture") {
  const Context context;
  OverlayScene scene;
  scene.resize(1U);
  Shape line = shape(SHAPE_KIND_LINE, 0.0F, 0.0F);
  line.x2 = 500.0F;
  line.y2 = 1000.0F;
  line.style.width = 2.0F;
  line.style.stroke = PAINT_COLOR_FOCUS;
  REQUIRE(scene.add(0U, line));
  Shape rect = shape(SHAPE_KIND_RECT, 100.0F, 200.0F);
  rect.x2 = 50.0F;
  rect.y2 = 100.0F;
  rect.style.fill = PAINT_COLOR_RAISED;
  rect.style.radius = 3.0F;
  REQUIRE(scene.add(0U, rect));
  Shape circle = shape(SHAPE_KIND_CIRCLE, 500.0F, 500.0F);
  circle.radius = 50.0F;
  REQUIRE(scene.add(0U, circle));
  Shape text = shape(SHAPE_KIND_TEXT, 10.0F, 20.0F);
  text.text = "hi";
  REQUIRE(scene.add(0U, text));

  const Painted commands = paint(scene);

  const double none = -1.0;
  const std::vector<double> wanted = {
      200.0, 400.0,
      // The line, with its color and width.
      code(OVERLAY_COMMAND_LINE), 0.0, 0.0, 100.0, 200.0,
      packed(ui::COLOR_TOKEN_FOCUS), 2.0,
      // A rectangle with a fill and no stroke.
      code(OVERLAY_COMMAND_RECT), 20.0, 40.0, 10.0, 20.0,
      packed(ui::COLOR_TOKEN_RAISED), none, 1.0, 3.0,
      // A circle with neither: a stroke of the text's color.
      code(OVERLAY_COMMAND_CIRCLE), 100.0, 100.0, 10.0, none,
      packed(ui::COLOR_TOKEN_TEXT), 1.0,
      // Text of the normal size, at its top left corner.
      code(OVERLAY_COMMAND_TEXT), 2.0, 4.0, 14.0, 0.0,
      packed(ui::COLOR_TOKEN_TEXT), 0.0};
  CHECK(commands.numbers == wanted);
  CHECK(commands.texts == std::vector<std::string>{"hi"});
}

TEST_CASE("Overlay paint: hidden shapes and a hidden overlay draw nothing") {
  const Context context;
  OverlayScene scene;
  scene.resize(2U);
  REQUIRE(scene.add(0U, shape(SHAPE_KIND_CIRCLE, 0.0F, 0.0F)));
  REQUIRE(scene.add(1U, shape(SHAPE_KIND_CIRCLE, 0.0F, 0.0F)));
  scene.setVisible(0U, false);

  CHECK(paint(scene).numbers.size() == 2U + 7U);  // the shape of slot 1

  scene.setShown(false);
  CHECK(paint(scene).numbers == std::vector<double>{200.0, 400.0});
}

TEST_CASE("Overlay paint: a selection has a box, its size, and a cross") {
  const Context context;
  OverlayScene scene;
  scene.resize(1U);
  REQUIRE(scene.startCapture(0U, 1U, CAPTURE_KIND_REGION).has_value());
  scene.pointer({POINTER_KIND_PRESS, 100.0F, 100.0F, 0.0F}, SHORTEST);
  scene.pointer({POINTER_KIND_MOVE, 300.0F, 500.0F, 0.0F}, SHORTEST);

  const Painted commands = paint(scene, Point{150.0F, 150.0F});

  const std::vector<double>& numbers = commands.numbers;
  REQUIRE(numbers.size() > 11U);
  // The box: from (20, 20) to (60, 100) in the picture.
  CHECK(numbers[2] == code(OVERLAY_COMMAND_RECT));
  CHECK(numbers[3] == 20.0);
  CHECK(numbers[4] == 20.0);
  CHECK(numbers[5] == 40.0);
  CHECK(numbers[6] == 80.0);
  CHECK(numbers[8] == packed(ui::COLOR_TOKEN_FOCUS));
  // The tag under its far corner, with the size in display pixels.
  CHECK(numbers[11] == code(OVERLAY_COMMAND_TAG));
  CHECK(numbers[12] == 60.0);
  CHECK(commands.texts == std::vector<std::string>{"200 \xc3\x97 400"});
  // Then four lines of the cross, around the mouse.
  CHECK(numbers.size() == 11U + 12U + 4U * 7U);
  CHECK(numbers[23] == code(OVERLAY_COMMAND_LINE));
  CHECK(numbers[24] == 150.0 - 100.0 - 10.0);
  CHECK(ImGui::GetMouseCursor() == ImGuiMouseCursor_None);
}

TEST_CASE("Overlay paint: the same scene gives the same list") {
  const Context context;
  OverlayScene scene;
  scene.resize(1U);
  REQUIRE(scene.add(0U, shape(SHAPE_KIND_CIRCLE, 0.0F, 0.0F)));
  OverlayCommands first;
  first.begin(PICTURE);
  paintOverlay(first, {PICTURE, DISPLAY, std::nullopt}, scene, look());
  OverlayCommands second;
  second.begin(PICTURE);
  paintOverlay(second, {PICTURE, DISPLAY, std::nullopt}, scene, look());
  CHECK(second == first);

  REQUIRE(scene.add(0U, shape(SHAPE_KIND_CIRCLE, 1.0F, 0.0F)));
  second.begin(PICTURE);
  paintOverlay(second, {PICTURE, DISPLAY, std::nullopt}, scene, look());
  CHECK_FALSE(second == first);
}

}  // namespace iv::plugin
