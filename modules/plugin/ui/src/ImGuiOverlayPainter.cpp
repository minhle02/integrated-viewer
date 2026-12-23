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

  ImVec2 point(const float i_x, const float i_y) const {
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

ui::FontRef fontOf(const ui::Look& i_look, const TextSize i_size) {
  ui::FontRef font = i_look.fonts.text;
  if (i_size == TEXT_SIZE_SMALL) {
    font = i_look.fonts.header;
  } else if (i_size == TEXT_SIZE_TITLE) {
    font.size = TITLE_TEXT_SIZE;
  }
  return font;
}

void paintShape(ImDrawList& o_list, const Mapping& i_map, const Shape& i_shape,
                const ui::Look& i_look) {
  const PaintContext context{&o_list, i_look, i_shape.alpha};
  const DrawStyle& style = i_shape.style;
  const uint32_t stroke =
      PanelPaint::paint(context, style.stroke.value_or(PAINT_COLOR_TEXT));
  switch (i_shape.kind) {
    case SHAPE_KIND_LINE:
      o_list.AddLine(i_map.point(i_shape.x, i_shape.y),
                     i_map.point(i_shape.x2, i_shape.y2), stroke, style.width);
      break;
    case SHAPE_KIND_RECT: {
      const ImVec2 first = i_map.point(i_shape.x, i_shape.y);
      const ImVec2 second =
          i_map.point(i_shape.x + i_shape.x2, i_shape.y + i_shape.y2);
      const ImVec2 low(std::min(first.x, second.x),
                       std::min(first.y, second.y));
      const ImVec2 high(std::max(first.x, second.x),
                        std::max(first.y, second.y));
      if (style.fill) {
        o_list.AddRectFilled(low, high, PanelPaint::paint(context, *style.fill),
                             style.radius);
      }
      if (style.stroke || !style.fill) {
        o_list.AddRect(low, high, stroke, style.radius, style.width);
      }
      break;
    }
    case SHAPE_KIND_CIRCLE: {
      const ImVec2 center = i_map.point(i_shape.x, i_shape.y);
      const float radius = i_map.length(i_shape.radius);
      if (style.fill) {
        o_list.AddCircleFilled(center, radius,
                               PanelPaint::paint(context, *style.fill));
      }
      if (style.stroke || !style.fill) {
        o_list.AddCircle(center, radius, stroke, 0, style.width);
      }
      break;
    }
    case SHAPE_KIND_TEXT: {
      // Text takes the fill, as in Custom, or else the stroke.
      const PaintColor color =
          style.fill.value_or(style.stroke.value_or(PAINT_COLOR_TEXT));
      const ui::FontRef font = fontOf(i_look, style.size);
      o_list.AddText(font.font, font.size, i_map.point(i_shape.x, i_shape.y),
                     PanelPaint::paint(context, color), i_shape.text.c_str());
      break;
    }
    case SHAPE_KIND_MAX:
      break;
  }
}

void paintSelection(ImDrawList& o_list, const Mapping& i_map,
                    const SelectionBox& i_box, const ui::Look& i_look) {
  const PaintContext context{&o_list, i_look, 1.0F};
  const ImVec2 low = i_map.point(i_box.x, i_box.y);
  const ImVec2 high =
      i_map.point(i_box.x + i_box.width, i_box.y + i_box.height);
  const uint32_t focus = PanelPaint::color(context, ui::COLOR_TOKEN_FOCUS);
  o_list.AddRectFilled(low, high, PanelPaint::faded(focus, SELECTION_FILL));
  o_list.AddRect(low, high, focus, 0.0F, SELECTION_LINE);
  // The size in display pixels, under the far corner.
  const std::string label = std::format(
      "{} \xc3\x97 {}", std::lround(i_box.width), std::lround(i_box.height));
  const ui::FontRef font = i_look.fonts.header;
  const float width =
      font.font->CalcTextSizeA(font.size, FLT_MAX, 0.0F, label.c_str()).x +
      2.0F * TAG_PADDING;
  const ImVec2 tagLow(high.x - width, high.y + TAG_GAP);
  const ImVec2 tagHigh(high.x, high.y + TAG_GAP + TAG_HEIGHT);
  o_list.AddRectFilled(tagLow, tagHigh,
                       PanelPaint::color(context, ui::COLOR_TOKEN_RAISED),
                       TAG_RADIUS);
  o_list.AddRect(tagLow, tagHigh,
                 PanelPaint::color(context, ui::COLOR_TOKEN_STRONG),
                 TAG_RADIUS);
  o_list.AddText(font.font, font.size,
                 ImVec2(tagLow.x + TAG_PADDING,
                        tagLow.y + (TAG_HEIGHT - font.size) / 2.0F),
                 PanelPaint::color(context, ui::COLOR_TOKEN_TEXT),
                 label.c_str());
}

void paintCross(ImDrawList& o_list, const Point& i_at, const ui::Look& i_look) {
  const PaintContext context{&o_list, i_look, 1.0F};
  const ImVec2 at(std::round(i_at.x), std::round(i_at.y));
  const uint32_t colors[] = {PanelPaint::color(context, ui::COLOR_TOKEN_TABLE),
                             PanelPaint::color(context, ui::COLOR_TOKEN_TEXT)};
  const float widths[] = {CROSS_EDGE, CROSS_WIDTH};
  for (size_t index = 0U; index < 2U; ++index) {
    const float arm = CROSS_ARM + (index == 0U ? 1.0F : 0.0F);
    o_list.AddLine(ImVec2(at.x - arm, at.y), ImVec2(at.x + arm, at.y),
                   colors[index], widths[index]);
    o_list.AddLine(ImVec2(at.x, at.y - arm), ImVec2(at.x, at.y + arm),
                   colors[index], widths[index]);
  }
}

}  // namespace

void ImGuiOverlayPainter::paint(const ScreenFrame& i_frame,
                                const OverlayScene& i_scene,
                                const ui::Look& i_look) {
  if (!i_scene.shown() || i_frame.display.width == 0U ||
      i_frame.display.height == 0U || i_frame.picture.width <= 0.0F ||
      i_frame.picture.height <= 0.0F) {
    return;
  }
  ImDrawList& list = *ImGui::GetWindowDrawList();
  const Mapping map(i_frame);
  const Rect& picture = i_frame.picture;
  list.PushClipRect(
      ImVec2(picture.x, picture.y),
      ImVec2(picture.x + picture.width, picture.y + picture.height), true);
  for (uint32_t slot = 0U; slot < i_scene.slots(); ++slot) {
    const Drawing& drawing = i_scene.drawing(slot);
    if (!drawing.visible) {
      continue;
    }
    for (const Shape& shape : drawing.shapes) {
      paintShape(list, map, shape, i_look);
    }
  }
  const auto& capture = i_scene.capture();
  const bool selecting =
      capture.has_value() && capture->kind != CAPTURE_KIND_EVENTS;
  if (const auto box = i_scene.selection()) {
    paintSelection(list, map, *box, i_look);
  }
  list.PopClipRect();
  // Dear ImGui has no cross cursor: the app draws one in place of the system's.
  if (selecting && i_frame.mouse) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_None);
    paintCross(list, *i_frame.mouse, i_look);
  }
}

}  // namespace iv::plugin
