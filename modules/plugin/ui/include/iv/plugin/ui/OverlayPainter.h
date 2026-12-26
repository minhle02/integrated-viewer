#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "iv/plugin/core/DeviceChannels.h"
#include "iv/plugin/core/Geometry.h"
#include "iv/plugin/core/OverlayScene.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Look.h"

namespace iv::plugin {

// Where the overlay is in this frame: the rectangle of the picture on the
// screen, in UI units, and the display that it shows.
struct ScreenFrame {
  Rect picture;
  ScreenInfo display;
  // The mouse over the picture, in UI units. None when it is not over it.
  std::optional<Point> mouse;
};

// Draws the overlay over the picture: the shapes of each plugin in the order
// of the slots, then the rectangle of a selection, then its cross.
class OverlayPainter {
 public:
  OverlayPainter() = default;
  OverlayPainter(const OverlayPainter&) = delete;
  OverlayPainter& operator=(const OverlayPainter&) = delete;
  virtual ~OverlayPainter() = default;

  virtual void paint(const ScreenFrame& i_frame, const OverlayScene& i_scene,
                     const ui::Look& i_look) = 0;
};

// A font of the overlay: the font of Dear ImGui, and whether it is the strong
// one, for a canvas that has its own fonts.
struct OverlayFont {
  ui::FontRef ref;
  bool strong = false;
};

// How a rectangle or a circle is drawn. No fill and no stroke: nothing.
struct ShapePaint {
  std::optional<uint32_t> fill;
  std::optional<uint32_t> stroke;
  float width = 1.0F;   // of the stroke, in UI units
  float radius = 0.0F;  // of a rectangle's corners, in UI units
};

// A short text in a box with a frame, such as the size of a selection.
struct TagStyle {
  OverlayFont font;
  float height = 0.0F;
  float padding = 0.0F;  // at each side of the text
  float radius = 0.0F;
  uint32_t fill = 0U;
  uint32_t frame = 0U;
  uint32_t text = 0U;
};

// What the overlay is drawn with. Points and sizes are in UI units, on the
// screen. A color is Dear ImGui's (IM_COL32): red in the low byte, alpha in the
// high byte.
class OverlayCanvas {
 public:
  OverlayCanvas() = default;
  OverlayCanvas(const OverlayCanvas&) = delete;
  OverlayCanvas& operator=(const OverlayCanvas&) = delete;
  virtual ~OverlayCanvas() = default;

  // What is drawn until unclip is cut to i_rect.
  virtual void clip(const Rect& i_rect) = 0;
  virtual void unclip() = 0;
  virtual void line(const Point& i_from, const Point& i_to, uint32_t i_color,
                    float i_width) = 0;
  // i_low is the top left corner, i_high the bottom right one.
  virtual void rect(const Point& i_low, const Point& i_high,
                    const ShapePaint& i_paint) = 0;
  virtual void circle(const Point& i_center, float i_radius,
                      const ShapePaint& i_paint) = 0;
  // i_at is the top left corner of the text.
  virtual void text(const Point& i_at, const OverlayFont& i_font,
                    uint32_t i_color, std::string_view i_text) = 0;
  // A tag whose top right corner is at i_corner. Its width fits the text.
  virtual void tag(const Point& i_corner, const TagStyle& i_style,
                   std::string_view i_text) = 0;
};

// Draws the overlay of this frame with o_canvas. During a selection, it also
// hides the cursor of Dear ImGui: the canvas draws a cross in its place.
void paintOverlay(OverlayCanvas& o_canvas, const ScreenFrame& i_frame,
                  const OverlayScene& i_scene, const ui::Look& i_look);

// The painter of the desktop: Dear ImGui, in the draw list of the window that
// holds the picture, cut to the picture.
class ImGuiOverlayPainter final : public OverlayPainter {
 public:
  void paint(const ScreenFrame& i_frame, const OverlayScene& i_scene,
             const ui::Look& i_look) override;
};

// The codes of OverlayCommands. The page's BrowserOverlay.js reads them, so a
// change here is a change there.
enum OverlayCommand : uint8_t {
  // x1 y1 x2 y2 color width
  OVERLAY_COMMAND_LINE = 0,
  // x y width height fill stroke lineWidth radius; a color of -1 is none
  OVERLAY_COMMAND_RECT,
  // x y radius fill stroke lineWidth
  OVERLAY_COMMAND_CIRCLE,
  // x y size strong color text
  OVERLAY_COMMAND_TEXT,
  // right top height padding radius size strong fill frame color text
  OVERLAY_COMMAND_TAG,
  OVERLAY_COMMAND_MAX,
};

// A canvas that writes what it draws as a list of numbers, for a painter that
// draws in another place: the page's canvas on the web. The list starts with
// the width and height of the picture. Then each command is its code and its
// numbers. Points are from the corner of the picture. A text is the index of a
// string in texts(). Clips are dropped: the page's canvas has the size of the
// picture.
class OverlayCommands final : public OverlayCanvas {
 public:
  // Starts a new list for a picture at i_picture.
  void begin(const Rect& i_picture);
  const std::vector<double>& numbers() const;
  const std::vector<std::string>& texts() const;
  bool operator==(const OverlayCommands& i_other) const;

  void clip(const Rect& i_rect) override;
  void unclip() override;
  void line(const Point& i_from, const Point& i_to, uint32_t i_color,
            float i_width) override;
  void rect(const Point& i_low, const Point& i_high,
            const ShapePaint& i_paint) override;
  void circle(const Point& i_center, float i_radius,
              const ShapePaint& i_paint) override;
  void text(const Point& i_at, const OverlayFont& i_font, uint32_t i_color,
            std::string_view i_text) override;
  void tag(const Point& i_corner, const TagStyle& i_style,
           std::string_view i_text) override;

 private:
  void point(const Point& i_point);
  void color(const std::optional<uint32_t>& i_color);
  void textIndex(std::string_view i_text);

  Point m_origin;
  std::vector<double> m_numbers;
  std::vector<std::string> m_texts;
};

}  // namespace iv::plugin
