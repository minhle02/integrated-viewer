#pragma once

// Private to the module: how the ready components are drawn. All colors are the
// UI kit's tokens, so a card follows the theme.

#include <imgui.h>

#include <cstdint>
#include <optional>
#include <string_view>

#include "iv/plugin/core/Component.h"
#include "iv/plugin/core/CustomCanvas.h"
#include "iv/plugin/core/Geometry.h"
#include "iv/plugin/core/RotaryGeometry.h"
#include "iv/plugin/core/SliderGeometry.h"
#include "iv/ui/Look.h"

namespace iv::plugin {

// What a drawing call needs: the list to draw in, the theme, and how faded the
// content is (a card is faded while there is no mirror).
struct PaintContext {
  ImDrawList* list = nullptr;
  ui::Look look;
  float alpha = 1.0F;
};

// How the mouse is on a part.
struct PartState {
  bool hovered = false;
  bool held = false;
};

class PanelPaint {
 public:
  static ImVec2 point(const Point& i_point);
  static ImVec2 corner(const Rect& i_rect);
  static ImVec2 farCorner(const Rect& i_rect);

  static uint32_t color(const PaintContext& i_context, ui::ColorToken i_token);
  static uint32_t paint(const PaintContext& i_context, PaintColor i_color);
  // The color with its alpha multiplied.
  static uint32_t faded(uint32_t i_color, float i_alpha);

  // The text as capitals, with the room between letters that i_spacing gives.
  static float spacedWidth(const ui::FontRef& i_font, std::string_view i_text,
                           float i_spacing);
  static void spacedText(const PaintContext& i_context,
                         const ui::FontRef& i_font, const ImVec2& i_at,
                         std::string_view i_text, float i_spacing,
                         uint32_t i_color);

  // The block behind a grid that has a title, and the title.
  static void gridBackground(const PaintContext& i_context,
                             const GridLayout& i_grid, const Rect& i_rect);

  static void iconButton(const PaintContext& i_context,
                         const IconButton& i_button, const Rect& i_rect,
                         const PartState& i_state);

  // How the mouse is on the parts of a slider.
  struct SliderState {
    PartState less;
    PartState more;
    PartState track;  // held: the thumb is being dragged
  };
  static void slider(const PaintContext& i_context, const Slider& i_slider,
                     const Rect& i_rect, const SliderState& i_state);

  // i_hover and i_held are parts of the knob, if the mouse is on one or one is
  // held.
  static void rotary(const PaintContext& i_context, const RotaryControl& i_knob,
                     const Rect& i_rect,
                     const std::optional<RotaryPart>& i_hover,
                     const std::optional<RotaryPart>& i_held);

  // The card around the content of a plugin. i_edge is the color of the border.
  static void cardFrame(const PaintContext& i_context, const Rect& i_rect,
                        uint32_t i_edge);
};

}  // namespace iv::plugin
