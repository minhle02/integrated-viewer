#include "PanelPaint.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>
#include <tuple>

#include "iv/plugin/core/IconNames.h"
#include "iv/plugin/core/Layout.h"
#include "iv/ui/Theme.h"

namespace iv::plugin {
namespace {

constexpr float CORNER = 6.0F;
constexpr float KNOB_SEGMENTS_PER_RADIAN = 6.0F;
constexpr float TEXT_LETTER_SPACING = 0.8F;
constexpr float TITLE_LETTER_SPACING = 2.0F;
constexpr float BUTTON_ICON_SIZE = 16.0F;
constexpr float BUTTON_TEXT_SIZE = 10.0F;
// Where the icon and the text of a button are, from its top.
constexpr float BUTTON_ICON_TOP = 10.0F;
constexpr float BUTTON_TEXT_TOP = 33.0F;
constexpr float SLIDER_TRACK_THICKNESS = 4.0F;
constexpr float PI = std::numbers::pi_v<float>;

static_assert(PAINT_COLOR_ON_ACCENT ==
              static_cast<uint8_t>(ui::COLOR_TOKEN_ON_ACCENT));
static_assert(PAINT_COLOR_HIT_TEXT ==
              static_cast<uint8_t>(ui::COLOR_TOKEN_HIT_TEXT));
static_assert(PAINT_COLOR_RED == PAINT_COLOR_HIT_TEXT + 1U);
static_assert(PAINT_COLOR_BROWN - PAINT_COLOR_RED + 1U == ui::MARK_COLOR_MAX);

int32_t segmentsFor(const float i_radius, const float i_angle) {
  return std::max(2, static_cast<int32_t>(std::ceil(
                         std::abs(i_angle) * KNOB_SEGMENTS_PER_RADIAN *
                         std::max(1.0F, i_radius / 40.0F))));
}

ImVec2 at(const ImVec2& i_center, const float i_radius, const float i_angle) {
  return {i_center.x + i_radius * std::cos(i_angle),
          i_center.y + i_radius * std::sin(i_angle)};
}

// A part of the ring between two radii and two angles, which a path fills.
void sectorPath(ImDrawList& o_list, const ImVec2& i_center, const float i_inner,
                const float i_outer, const float i_from, const float i_to) {
  const int32_t segments = segmentsFor(i_outer, i_to - i_from);
  o_list.PathArcTo(i_center, i_outer, i_from, i_to, segments);
  o_list.PathArcTo(i_center, i_inner, i_to, i_from, segments);
}

void sector(ImDrawList& o_list, const ImVec2& i_center, const float i_inner,
            const float i_outer, const float i_from, const float i_to,
            const uint32_t i_fill, const uint32_t i_edge) {
  sectorPath(o_list, i_center, i_inner, i_outer, i_from, i_to);
  o_list.PathFillConcave(i_fill);
  sectorPath(o_list, i_center, i_inner, i_outer, i_from, i_to);
  o_list.PathStroke(i_edge, 1.0F, ImDrawFlags_Closed);
}

// A curved arrow on the ring: the arc from i_from to i_to, with a head.
void curvedArrow(ImDrawList& o_list, const ImVec2& i_center,
                 const float i_radius, const float i_from, const float i_to,
                 const uint32_t i_color, const float i_head) {
  o_list.PathArcTo(i_center, i_radius, i_from, i_to,
                   segmentsFor(i_radius, i_to - i_from));
  o_list.PathStroke(i_color, 1.6F);
  const ImVec2 end = at(i_center, i_radius, i_to);
  // The direction of travel at the end of the arc.
  const float heading = i_to + (i_to > i_from ? PI / 2.0F : -PI / 2.0F);
  const float spread = 0.45F * PI;
  for (const float side : {-1.0F, 1.0F}) {
    const float angle = heading + PI + side * spread;
    o_list.AddLine(end,
                   ImVec2(end.x + i_head * std::cos(angle),
                          end.y + i_head * std::sin(angle)),
                   i_color, 1.6F);
  }
}

}  // namespace

ImVec2 PanelPaint::point(const Point& i_point) {
  return {i_point.x, i_point.y};
}

ImVec2 PanelPaint::corner(const Rect& i_rect) { return {i_rect.x, i_rect.y}; }

ImVec2 PanelPaint::farCorner(const Rect& i_rect) {
  return {i_rect.x + i_rect.width, i_rect.y + i_rect.height};
}

uint32_t PanelPaint::faded(const uint32_t i_color, const float i_alpha) {
  const auto alpha = static_cast<uint32_t>(
      static_cast<float>(i_color >> IM_COL32_A_SHIFT) * i_alpha);
  return (i_color & ~IM_COL32_A_MASK) | (alpha << IM_COL32_A_SHIFT);
}

uint32_t PanelPaint::color(const PaintContext& i_context,
                           const ui::ColorToken i_token) {
  return faded(
      ui::Theme::packed(ui::Theme::color(i_context.look.theme, i_token)),
      i_context.alpha);
}

uint32_t PanelPaint::paint(const PaintContext& i_context,
                           const PaintColor i_color) {
  if (i_color <= PAINT_COLOR_HIT_TEXT) {
    return color(i_context, static_cast<ui::ColorToken>(i_color));
  }
  return faded(ui::Theme::packed(ui::Theme::mark(
                   i_context.look.theme,
                   static_cast<ui::MarkColor>(i_color - PAINT_COLOR_RED))),
               i_context.alpha);
}

float PanelPaint::spacedWidth(const ui::FontRef& i_font,
                              const std::string_view i_text,
                              const float i_spacing) {
  float width = 0.0F;
  for (const char letter : i_text) {
    const std::string one(1U, letter);
    width +=
        i_font.font->CalcTextSizeA(i_font.size, FLT_MAX, 0.0F, one.c_str()).x +
        i_spacing;
  }
  return std::max(0.0F, width - i_spacing);
}

void PanelPaint::spacedText(const PaintContext& i_context,
                            const ui::FontRef& i_font, const ImVec2& i_at,
                            const std::string_view i_text,
                            const float i_spacing, const uint32_t i_color) {
  float x = i_at.x;
  for (const char letter : i_text) {
    const std::string one(1U, letter);
    i_context.list->AddText(i_font.font, i_font.size, ImVec2(x, i_at.y),
                            i_color, one.c_str());
    x += i_font.font->CalcTextSizeA(i_font.size, FLT_MAX, 0.0F, one.c_str()).x +
         i_spacing;
  }
}

void PanelPaint::cardFrame(const PaintContext& i_context, const Rect& i_rect,
                           const uint32_t i_edge) {
  i_context.list->AddRectFilled(corner(i_rect), farCorner(i_rect),
                                color(i_context, ui::COLOR_TOKEN_BAR), CORNER);
  i_context.list->AddRect(corner(i_rect), farCorner(i_rect), i_edge, CORNER);
}

void PanelPaint::gridBackground(const PaintContext& i_context,
                                const GridLayout& i_grid, const Rect& i_rect) {
  if (i_grid.title.empty()) {
    return;
  }
  ImDrawList& list = *i_context.list;
  list.AddRectFilled(corner(i_rect), farCorner(i_rect),
                     color(i_context, ui::COLOR_TOKEN_RAISED), CORNER);
  list.AddRect(corner(i_rect), farCorner(i_rect),
               color(i_context, ui::COLOR_TOKEN_LINE), CORNER);
  std::string title = i_grid.title;
  std::ranges::transform(title, title.begin(), [](const char i_letter) {
    return static_cast<char>(
        std::toupper(static_cast<unsigned char>(i_letter)));
  });
  const ui::FontRef& font = i_context.look.fonts.header;
  const float width = spacedWidth(font, title, TITLE_LETTER_SPACING);
  spacedText(i_context, font,
             ImVec2(i_rect.x + (i_rect.width - width) / 2.0F,
                    i_rect.y + GRID_PADDING + 2.0F),
             title, TITLE_LETTER_SPACING,
             color(i_context, ui::COLOR_TOKEN_DIM));
}

void PanelPaint::iconButton(const PaintContext& i_context,
                            const IconButton& i_button, const Rect& i_rect,
                            const PartState& i_state) {
  ImDrawList& list = *i_context.list;
  ui::ColorToken back = ui::COLOR_TOKEN_PANEL;
  ui::ColorToken edge = ui::COLOR_TOKEN_LINE;
  if (i_state.held) {
    back = ui::COLOR_TOKEN_SELECTED;
    edge = ui::COLOR_TOKEN_FOCUS;
  } else if (i_state.hovered) {
    back = ui::COLOR_TOKEN_HOVER;
    edge = ui::COLOR_TOKEN_STRONG;
  }
  list.AddRectFilled(corner(i_rect), farCorner(i_rect), color(i_context, back),
                     CORNER);
  list.AddRect(corner(i_rect), farCorner(i_rect), color(i_context, edge),
               CORNER);
  const uint32_t text = color(i_context, ui::COLOR_TOKEN_TEXT);
  if (!i_button.icon.empty()) {
    const ui::FontRef& font = i_context.look.fonts.text;
    const float width = font.font
                            ->CalcTextSizeA(BUTTON_ICON_SIZE, FLT_MAX, 0.0F,
                                            i_button.icon.c_str())
                            .x;
    list.AddText(font.font, BUTTON_ICON_SIZE,
                 ImVec2(i_rect.x + (i_rect.width - width) / 2.0F,
                        i_rect.y + BUTTON_ICON_TOP),
                 text, i_button.icon.c_str());
  }
  if (!i_button.text.empty()) {
    std::string label = i_button.text;
    std::ranges::transform(label, label.begin(), [](const char i_letter) {
      return static_cast<char>(
          std::toupper(static_cast<unsigned char>(i_letter)));
    });
    ui::FontRef font = i_context.look.fonts.header;
    font.size = BUTTON_TEXT_SIZE;
    const float width = spacedWidth(font, label, TEXT_LETTER_SPACING);
    // A label wider than the button is cut by the button's edge.
    list.PushClipRect(corner(i_rect), farCorner(i_rect), true);
    spacedText(i_context, font,
               ImVec2(i_rect.x + std::max(2.0F, (i_rect.width - width) / 2.0F),
                      i_rect.y + BUTTON_TEXT_TOP),
               label, TEXT_LETTER_SPACING, text);
    list.PopClipRect();
  }
}

void PanelPaint::slider(const PaintContext& i_context, const Slider& i_slider,
                        const Rect& i_rect, const SliderState& i_state) {
  ImDrawList& list = *i_context.list;
  const SliderParts parts = SliderGeometry::partsOf(i_rect);
  const ui::FontRef& font = i_context.look.fonts.text;

  // The value, over the middle.
  const std::string text = SliderGeometry::text(i_slider, i_slider.value);
  const float textWidth =
      font.font->CalcTextSizeA(font.size, FLT_MAX, 0.0F, text.c_str()).x;
  list.AddText(font.font, font.size,
               ImVec2(parts.value.x + (parts.value.width - textWidth) / 2.0F,
                      parts.value.y),
               color(i_context, ui::COLOR_TOKEN_TEXT), text.c_str());

  // The buttons at the ends. One at its end of the range is dim.
  const auto button = [&](const Rect& i_rect, const PartState& i_part,
                          const char* const i_icon, const bool i_atEnd) {
    ui::ColorToken back = ui::COLOR_TOKEN_PANEL;
    ui::ColorToken edge = ui::COLOR_TOKEN_LINE;
    if (i_part.held) {
      back = ui::COLOR_TOKEN_SELECTED;
      edge = ui::COLOR_TOKEN_FOCUS;
    } else if (i_part.hovered) {
      back = ui::COLOR_TOKEN_HOVER;
      edge = ui::COLOR_TOKEN_STRONG;
    }
    list.AddRectFilled(corner(i_rect), farCorner(i_rect),
                       color(i_context, back), CORNER);
    list.AddRect(corner(i_rect), farCorner(i_rect), color(i_context, edge),
                 CORNER);
    const std::string glyph = IconNames::glyphOf(i_icon).value_or("");
    const float width = font.font
                            ->CalcTextSizeA(BUTTON_ICON_SIZE, FLT_MAX, 0.0F,
                                            glyph.c_str())
                            .x;
    list.AddText(font.font, BUTTON_ICON_SIZE,
                 ImVec2(i_rect.x + (i_rect.width - width) / 2.0F,
                        i_rect.y + (i_rect.height - BUTTON_ICON_SIZE) / 2.0F),
                 color(i_context,
                       i_atEnd ? ui::COLOR_TOKEN_FAINT : ui::COLOR_TOKEN_TEXT),
                 glyph.c_str());
  };
  button(parts.less, i_state.less, "chevron-left",
         i_slider.value <= i_slider.min);
  button(parts.more, i_state.more, "chevron-right",
         i_slider.value >= i_slider.max);

  // The track, filled up to the thumb, and the thumb.
  const float x = SliderGeometry::thumbX(
      parts, SliderGeometry::fractionOf(i_slider, i_slider.value));
  const float half = SLIDER_TRACK_THICKNESS / 2.0F;
  list.AddRectFilled(ImVec2(parts.first, parts.line - half),
                     ImVec2(parts.last, parts.line + half),
                     color(i_context, ui::COLOR_TOKEN_STRONG), half);
  list.AddRectFilled(ImVec2(parts.first, parts.line - half),
                     ImVec2(x, parts.line + half),
                     color(i_context, ui::COLOR_TOKEN_ACCENT), half);
  const bool active = i_state.track.held || i_state.track.hovered;
  list.AddCircleFilled(ImVec2(x, parts.line), parts.thumbRadius,
                       color(i_context, active ? ui::COLOR_TOKEN_ACCENT
                                               : ui::COLOR_TOKEN_TEXT));
  list.AddCircle(ImVec2(x, parts.line), parts.thumbRadius,
                 color(i_context, ui::COLOR_TOKEN_BAR), 0, 1.5F);
}

void PanelPaint::rotary(const PaintContext& i_context,
                        const RotaryControl& i_knob, const Rect& i_rect,
                        const std::optional<RotaryPart>& i_hover,
                        const std::optional<RotaryPart>& i_held) {
  ImDrawList& list = *i_context.list;
  const float radius = i_knob.size / 2.0F;
  const ImVec2 center(i_rect.x + i_rect.width / 2.0F,
                      i_rect.y + i_rect.height / 2.0F);
  const float outer = radius - 1.0F;
  const float ring = ROTARY_RING_RADIUS * radius;
  const float inner = ROTARY_CENTER_RADIUS * radius;
  const auto fillOf = [&](const RotaryPart& i_this,
                          const ui::ColorToken i_idle) {
    if (i_held && *i_held == i_this) {
      return color(i_context, ui::COLOR_TOKEN_SELECTED);
    }
    if (!i_held && i_hover && *i_hover == i_this) {
      return color(i_context, ui::COLOR_TOKEN_HOVER);
    }
    return color(i_context, i_idle);
  };
  const auto edgeOf = [&](const RotaryPart& i_this,
                          const ui::ColorToken i_idle) {
    if (i_held && *i_held == i_this) {
      return color(i_context, ui::COLOR_TOKEN_FOCUS);
    }
    if (!i_held && i_hover && *i_hover == i_this) {
      return color(i_context, ui::COLOR_TOKEN_STRONG);
    }
    return color(i_context, i_idle);
  };

  // The nudge buttons, with a chevron each. Angles from the top, clockwise.
  const float step = 2.0F * PI / static_cast<float>(i_knob.nudges);
  const uint32_t chevron = color(i_context, ui::COLOR_TOKEN_DIM);
  for (uint32_t index = 0U; index < i_knob.nudges; ++index) {
    const RotaryPart part{ROTARY_PART_KIND_NUDGE,
                          RotaryGeometry::directionOf(i_knob.nudges, index)};
    const float middle = static_cast<float>(index) * step - PI / 2.0F;
    sector(list, center, ring, outer, middle - step / 2.0F,
           middle + step / 2.0F, fillOf(part, ui::COLOR_TOKEN_PANEL),
           edgeOf(part, ui::COLOR_TOKEN_LINE));
    const float between = (ring + outer) / 2.0F;
    const float size = 0.07F * radius;
    const ImVec2 tip = at(center, between + size * 0.5F, middle);
    const ImVec2 one = at(center, between - size * 0.5F, middle - 0.12F);
    const ImVec2 two = at(center, between - size * 0.5F, middle + 0.12F);
    const std::array<ImVec2, 3> points = {one, tip, two};
    list.AddPolyline(points.data(), 3, chevron, 1.5F, 0);
  }

  // The ring, with its two halves.
  list.AddCircleFilled(center, ring, color(i_context, ui::COLOR_TOKEN_RAISED),
                       segmentsFor(ring, 2.0F * PI));
  const RotaryPart left{ROTARY_PART_KIND_RING_COUNTER_CLOCKWISE, DIRECTION_UP};
  const RotaryPart right{ROTARY_PART_KIND_RING_CLOCKWISE, DIRECTION_UP};
  for (const auto& [part, from, to] :
       {std::tuple{left, PI / 2.0F, 3.0F * PI / 2.0F},
        std::tuple{right, -PI / 2.0F, PI / 2.0F}}) {
    const bool held = i_held && *i_held == part;
    const bool hover = !i_held && i_hover && *i_hover == part;
    if (held || hover) {
      sectorPath(list, center, inner, ring - 0.5F, from, to);
      list.PathFillConcave(color(
          i_context, held ? ui::COLOR_TOKEN_SELECTED : ui::COLOR_TOKEN_HOVER));
    }
  }
  list.AddCircle(center, ring, color(i_context, ui::COLOR_TOKEN_STRONG),
                 segmentsFor(ring, 2.0F * PI));
  const float arrowRadius = (inner + ring) / 2.0F;
  const uint32_t arrow = color(i_context, ui::COLOR_TOKEN_DIM);
  const float head = std::max(3.0F, 0.06F * radius);
  curvedArrow(list, center, arrowRadius, 1.25F * PI, 0.75F * PI, arrow, head);
  curvedArrow(list, center, arrowRadius, -0.25F * PI, 0.25F * PI, arrow, head);

  // The center button.
  const RotaryPart middle{ROTARY_PART_KIND_CENTER, DIRECTION_UP};
  list.AddCircleFilled(center, inner, fillOf(middle, ui::COLOR_TOKEN_PANEL),
                       segmentsFor(inner, 2.0F * PI));
  list.AddCircle(center, inner, edgeOf(middle, ui::COLOR_TOKEN_STRONG),
                 segmentsFor(inner, 2.0F * PI));
}

}  // namespace iv::plugin
