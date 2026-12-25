#pragma once

// Private to the kit: the pieces its components are drawn from.

#include <imgui.h>

#include <cstdint>
#include <string_view>

#include "iv/ui/Look.h"
#include "iv/ui/TableSource.h"
#include "iv/ui/UserColor.h"

namespace iv::ui {

struct Rect {
  ImVec2 min;
  ImVec2 max;
};

// An area that takes the mouse, and what the mouse is doing with it.
struct Press {
  Rect area;
  bool clicked = false;
  bool hovered = false;
  bool held = false;
};

// One line of text and how it is set.
struct Label {
  std::string_view text;
  FontRef font;
  uint32_t color = 0U;
  TextAlign align = TEXT_ALIGN_LEFT;
  // Leans to the right, as italic text does. The kit has no italic font, so
  // the letters of the upright font are slanted.
  bool slanted = false;
};

class Draw {
 public:
  static uint32_t color(const Look& i_look, const ColorToken i_token);
  static uint32_t mark(const Look& i_look, const MarkColor i_mark);
  // A user color, the same in every theme, and the black or white that text
  // on it is drawn in.
  static uint32_t user(const UserColor i_color);
  static uint32_t userInk(const UserColor i_color);
  // The rounding of a control's corners, and of a popup's, in the theme.
  static float corner(const Look& i_look);
  static float popupCorner(const Look& i_look);

  static void fill(const Rect& i_area, const uint32_t i_color,
                   const float i_rounding = 0.0F);
  static void border(const Rect& i_area, const uint32_t i_color,
                     const float i_rounding = 0.0F,
                     const float i_thickness = 1.0F);

  static float width(const FontRef& i_font, const std::string_view i_text);

  // In the middle of the area's height, cut with "…" if it does not fit.
  static void text(const Rect& i_area, const Label& i_label);

  // An item of this size at the cursor, that takes the mouse as a button does.
  static Press press(const char* const i_id, const ImVec2& i_size);

  // The box of a checkbox, CHECK_BOX wide and high, with its top left at
  // i_at. i_row is the height of the row that it sits in, where the tick, an
  // icon, sits level with text. i_hovered: the mouse is over what the box
  // belongs to.
  static constexpr float CHECK_BOX = 14.0F;
  static void checkBox(const ImVec2& i_at, float i_row, bool i_checked,
                       bool i_hovered, const Look& i_look);
};

}  // namespace iv::ui
