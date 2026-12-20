#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace iv::plugin {

// The colors a plugin may name: the theme's tokens, then its mark colors, in
// the order of the UI kit's ColorToken and MarkColor. A plugin writes a name
// such as "accent" or "on-accent".
enum PaintColor : uint8_t {
  PAINT_COLOR_TABLE = 0,
  PAINT_COLOR_PANEL,
  PAINT_COLOR_BAR,
  PAINT_COLOR_RAISED,
  PAINT_COLOR_LINE,
  PAINT_COLOR_STRONG,
  PAINT_COLOR_HOVER,
  PAINT_COLOR_TEXT,
  PAINT_COLOR_DIM,
  PAINT_COLOR_FAINT,
  PAINT_COLOR_SELECTED,
  PAINT_COLOR_FOCUS,
  PAINT_COLOR_ACCENT,
  PAINT_COLOR_ON_ACCENT,
  PAINT_COLOR_HIT,
  PAINT_COLOR_HIT_TEXT,
  PAINT_COLOR_RED,
  PAINT_COLOR_ORANGE,
  PAINT_COLOR_YELLOW,
  PAINT_COLOR_OLIVE,
  PAINT_COLOR_GREEN,
  PAINT_COLOR_TEAL,
  PAINT_COLOR_BLUE,
  PAINT_COLOR_VIOLET,
  PAINT_COLOR_PINK,
  PAINT_COLOR_BROWN,
  PAINT_COLOR_MAX,
};

class PaintColors {
 public:
  static std::optional<PaintColor> named(std::string_view i_name);
};

enum TextSize : uint8_t {
  TEXT_SIZE_NORMAL = 0,
  TEXT_SIZE_SMALL,
  TEXT_SIZE_TITLE,
  TEXT_SIZE_MAX,
};

// How a drawing call looks. Shapes use `fill` and `stroke`. Text and icons use
// `fill` as their color.
struct DrawStyle {
  std::optional<PaintColor> fill;
  std::optional<PaintColor> stroke;
  float width = 1.0F;
  float radius = 0.0F;
  TextSize size = TEXT_SIZE_NORMAL;
};

// What the mouse did in an area that takes it, in this frame.
struct HitResult {
  bool pressed = false;
  bool held = false;
  bool released = false;
  bool hovered = false;
};

struct MouseInArea {
  float x = 0.0F;
  float y = 0.0F;
  float wheel = 0.0F;  // in steps of this frame, down is positive
};

// Where the drawing calls of a Custom area go. Every point is in the area, from
// its top left corner. The panel gives one for each frame of each area.
class CustomCanvas {
 public:
  CustomCanvas() = default;
  CustomCanvas(const CustomCanvas&) = delete;
  CustomCanvas& operator=(const CustomCanvas&) = delete;
  virtual ~CustomCanvas() = default;

  virtual void line(float i_x1, float i_y1, float i_x2, float i_y2,
                    const DrawStyle& i_style) = 0;
  virtual void rect(float i_x, float i_y, float i_width, float i_height,
                    const DrawStyle& i_style) = 0;
  virtual void circle(float i_x, float i_y, float i_radius,
                      const DrawStyle& i_style) = 0;
  // Angles in radians, 0 at the right, clockwise.
  virtual void arc(float i_x, float i_y, float i_radius, float i_from,
                   float i_to, const DrawStyle& i_style) = 0;
  virtual void text(float i_x, float i_y, std::string_view i_utf8,
                    const DrawStyle& i_style) = 0;
  // i_glyph is the icon as UTF-8.
  virtual void icon(float i_x, float i_y, std::string_view i_glyph,
                    const DrawStyle& i_style) = 0;
  // An area of the mouse. The id names it among the others of this area.
  virtual HitResult hit(std::string_view i_id, float i_x, float i_y,
                        float i_width, float i_height) = 0;
  virtual MouseInArea mouse() = 0;
};

}  // namespace iv::plugin
