#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <string>

#include "PanelPaint.h"
#include "iv/plugin/ui/OverlayPainter.h"
#include "iv/ui/Theme.h"
#include "iv/ui/Tokens.h"

namespace iv::plugin {
namespace {

constexpr float TITLE_TEXT_SIZE = 18.0F;
// The selection: its line, and the alpha of its fill.
constexpr float SELECTION_LINE = 1.5F;
constexpr float SELECTION_FILL = 0.12F;
// The tag of the selection's size, under its far corner.
constexpr float TAG_GAP = 6.0F;
constexpr float TAG_PADDING = 6.0F;
constexpr float TAG_HEIGHT = 18.0F;
constexpr float TAG_RADIUS = 2.0F;
// The cross that stands for the cursor during a selection: two arms of 9 UI
// units each way, 2 wide, on an edge 1 unit wider at each side.
constexpr float CROSS_ARM = 9.0F;
constexpr float CROSS_WIDTH = 2.0F;
constexpr float CROSS_EDGE = 4.0F;

// From display pixels to the screen, for the frame of this paint.
class Mapping {
 public:
  explicit Mapping(const ScreenFrame& i_frame)
      : m_frame(i_frame),
        m_scaleX(i_frame.picture.width /
                 static_cast<float>(i_frame.display.width)),
        m_scaleY(i_frame.picture.height /
                 static_cast<float>(i_frame.display.height)) {}

  Point point(const float i_x, const float i_y) const {
    return {m_frame.picture.x + i_x * m_scaleX,
            m_frame.picture.y + i_y * m_scaleY};
  }
  float length(const float i_pixels) const {
    return i_pixels * (m_scaleX + m_scaleY) / 2.0F;
  }

 private:
  const ScreenFrame& m_frame;
  float m_scaleX;
  float m_scaleY;
};

OverlayFont fontOf(const ui::Look& i_look, const TextSize i_size) {
  OverlayFont font{i_look.fonts.text, false};
  if (i_size == TEXT_SIZE_SMALL) {
    font = {i_look.fonts.header, true};
  } else if (i_size == TEXT_SIZE_TITLE) {
    font.ref.size = TITLE_TEXT_SIZE;
  }
  return font;
}

void paintShape(OverlayCanvas& o_canvas, const Mapping& i_map,
                const Shape& i_shape, const ui::Look& i_look) {
  const PaintContext context{nullptr, i_look, i_shape.alpha};
  const DrawStyle& style = i_shape.style;
  const uint32_t stroke =
      PanelPaint::paint(context, style.stroke.value_or(PAINT_COLOR_TEXT));
  // A rectangle or a circle with neither has a stroke of the text's color.
  ShapePaint paint{.fill = std::nullopt,
                   .stroke = std::nullopt,
                   .width = style.width,
                   .radius = style.radius};
  if (style.fill) {
    paint.fill = PanelPaint::paint(context, *style.fill);
  }
  if (style.stroke || !style.fill) {
    paint.stroke = stroke;
  }
  switch (i_shape.kind) {
    case SHAPE_KIND_LINE:
      o_canvas.line(i_map.point(i_shape.x, i_shape.y),
                    i_map.point(i_shape.x2, i_shape.y2), stroke, style.width);
      break;
    case SHAPE_KIND_RECT: {
      const Point first = i_map.point(i_shape.x, i_shape.y);
      const Point second =
          i_map.point(i_shape.x + i_shape.x2, i_shape.y + i_shape.y2);
      o_canvas.rect({std::min(first.x, second.x), std::min(first.y, second.y)},
                    {std::max(first.x, second.x), std::max(first.y, second.y)},
                    paint);
      break;
    }
    case SHAPE_KIND_CIRCLE:
      o_canvas.circle(i_map.point(i_shape.x, i_shape.y),
                      i_map.length(i_shape.radius), paint);
      break;
    case SHAPE_KIND_TEXT: {
      // Text takes the fill, as in Custom, or else the stroke.
      const PaintColor color =
          style.fill.value_or(style.stroke.value_or(PAINT_COLOR_TEXT));
      o_canvas.text(i_map.point(i_shape.x, i_shape.y),
                    fontOf(i_look, style.size),
                    PanelPaint::paint(context, color), i_shape.text);
      break;
    }
    case SHAPE_KIND_MAX:
      break;
  }
}

void paintSelection(OverlayCanvas& o_canvas, const Mapping& i_map,
                    const SelectionBox& i_box, const ui::Look& i_look) {
  const PaintContext context{nullptr, i_look, 1.0F};
  const Point low = i_map.point(i_box.x, i_box.y);
  const Point high = i_map.point(i_box.x + i_box.width, i_box.y + i_box.height);
  const uint32_t focus = PanelPaint::color(context, ui::COLOR_TOKEN_FOCUS);
  o_canvas.rect(low, high,
                {.fill = PanelPaint::faded(focus, SELECTION_FILL),
                 .stroke = focus,
                 .width = SELECTION_LINE,
                 .radius = 0.0F});
  // The size in display pixels, under the far corner.
  const std::string label = std::format(
      "{} \xc3\x97 {}", std::lround(i_box.width), std::lround(i_box.height));
  o_canvas.tag({high.x, high.y + TAG_GAP},
               {.font = {i_look.fonts.header, true},
                .height = TAG_HEIGHT,
                .padding = TAG_PADDING,
                .radius = TAG_RADIUS,
                .fill = PanelPaint::color(context, ui::COLOR_TOKEN_RAISED),
                .frame = PanelPaint::color(context, ui::COLOR_TOKEN_STRONG),
                .text = PanelPaint::color(context, ui::COLOR_TOKEN_TEXT)},
               label);
}

void paintCross(OverlayCanvas& o_canvas, const Point& i_at,
                const ui::Look& i_look) {
  const PaintContext context{nullptr, i_look, 1.0F};
  const Point at{std::round(i_at.x), std::round(i_at.y)};
  const uint32_t colors[] = {PanelPaint::color(context, ui::COLOR_TOKEN_TABLE),
                             PanelPaint::color(context, ui::COLOR_TOKEN_TEXT)};
  const float widths[] = {CROSS_EDGE, CROSS_WIDTH};
  for (size_t index = 0U; index < 2U; ++index) {
    const float arm = CROSS_ARM + (index == 0U ? 1.0F : 0.0F);
    o_canvas.line({at.x - arm, at.y}, {at.x + arm, at.y}, colors[index],
                  widths[index]);
    o_canvas.line({at.x, at.y - arm}, {at.x, at.y + arm}, colors[index],
                  widths[index]);
  }
}

ImVec2 vec(const Point& i_point) { return {i_point.x, i_point.y}; }

// Dear ImGui's draw list of the window that holds the picture.
class ImGuiCanvas final : public OverlayCanvas {
 public:
  explicit ImGuiCanvas(ImDrawList& o_list) : m_list(o_list) {}

  void clip(const Rect& i_rect) override {
    m_list.PushClipRect(
        ImVec2(i_rect.x, i_rect.y),
        ImVec2(i_rect.x + i_rect.width, i_rect.y + i_rect.height), true);
  }
  void unclip() override { m_list.PopClipRect(); }
  void line(const Point& i_from, const Point& i_to, const uint32_t i_color,
            const float i_width) override {
    m_list.AddLine(vec(i_from), vec(i_to), i_color, i_width);
  }
  void rect(const Point& i_low, const Point& i_high,
            const ShapePaint& i_paint) override {
    if (i_paint.fill) {
      m_list.AddRectFilled(vec(i_low), vec(i_high), *i_paint.fill,
                           i_paint.radius);
    }
    if (i_paint.stroke) {
      m_list.AddRect(vec(i_low), vec(i_high), *i_paint.stroke, i_paint.radius,
                     i_paint.width);
    }
  }
  void circle(const Point& i_center, const float i_radius,
              const ShapePaint& i_paint) override {
    if (i_paint.fill) {
      m_list.AddCircleFilled(vec(i_center), i_radius, *i_paint.fill);
    }
    if (i_paint.stroke) {
      m_list.AddCircle(vec(i_center), i_radius, *i_paint.stroke, 0,
                       i_paint.width);
    }
  }
  void text(const Point& i_at, const OverlayFont& i_font,
            const uint32_t i_color, const std::string_view i_text) override {
    m_list.AddText(i_font.ref.font, i_font.ref.size, vec(i_at), i_color,
                   i_text.data(), i_text.data() + i_text.size());
  }
  void tag(const Point& i_corner, const TagStyle& i_style,
           const std::string_view i_text) override {
    const ui::FontRef& font = i_style.font.ref;
    const float width =
        font.font
            ->CalcTextSizeA(font.size, FLT_MAX, 0.0F, i_text.data(),
                            i_text.data() + i_text.size())
            .x +
        2.0F * i_style.padding;
    const ImVec2 low(i_corner.x - width, i_corner.y);
    const ImVec2 high(i_corner.x, i_corner.y + i_style.height);
    m_list.AddRectFilled(low, high, i_style.fill, i_style.radius);
    m_list.AddRect(low, high, i_style.frame, i_style.radius);
    m_list.AddText(font.font, font.size,
                   ImVec2(low.x + i_style.padding,
                          low.y + (i_style.height - font.size) / 2.0F),
                   i_style.text, i_text.data(), i_text.data() + i_text.size());
  }

 private:
  ImDrawList& m_list;
};

}  // namespace

void paintOverlay(OverlayCanvas& o_canvas, const ScreenFrame& i_frame,
                  const OverlayScene& i_scene, const ui::Look& i_look) {
  if (!i_scene.shown() || i_frame.display.width == 0U ||
      i_frame.display.height == 0U || i_frame.picture.width <= 0.0F ||
      i_frame.picture.height <= 0.0F) {
    return;
  }
  const Mapping map(i_frame);
  o_canvas.clip(i_frame.picture);
  for (uint32_t slot = 0U; slot < i_scene.slots(); ++slot) {
    const Drawing& drawing = i_scene.drawing(slot);
    if (!drawing.visible) {
      continue;
    }
    for (const Shape& shape : drawing.shapes) {
      paintShape(o_canvas, map, shape, i_look);
    }
  }
  const auto& capture = i_scene.capture();
  const bool selecting =
      capture.has_value() && capture->kind != CAPTURE_KIND_EVENTS;
  if (const auto box = i_scene.selection()) {
    paintSelection(o_canvas, map, *box, i_look);
  }
  o_canvas.unclip();
  // Dear ImGui has no cross cursor: the app draws one in place of the system's.
  if (selecting && i_frame.mouse) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_None);
    paintCross(o_canvas, *i_frame.mouse, i_look);
  }
}

void ImGuiOverlayPainter::paint(const ScreenFrame& i_frame,
                                const OverlayScene& i_scene,
                                const ui::Look& i_look) {
  ImGuiCanvas canvas(*ImGui::GetWindowDrawList());
  paintOverlay(canvas, i_frame, i_scene, i_look);
}

}  // namespace iv::plugin
