#include "iv/ui/ColorPicker.h"

#include <imgui.h>

#include <cstdint>
#include <string>

#include "Draw.h"
#include "iv/ui/Icons.h"
#include "iv/ui/UserPalette.h"

namespace iv::ui {
namespace {

constexpr float SWATCH = 18.0F;
constexpr float HUES = static_cast<float>(USER_HUE_MAX);
// Between the squares of the menu, down the columns.
constexpr float GRID_ROW_GAP = 6.0F;
constexpr float CHIP = 10.0F;
constexpr const char* MORE_LABEL = "More colors";
constexpr const char* NOTE = "Middle row: the true colors";

FontRef smallFont(const Look& i_look) {
  return {i_look.fonts.text.font, i_look.fonts.header.size};
}

// The width of the button, with room for the square of a color that is not
// a true one.
float moreWidth(const Look& i_look) {
  return SPACING_8 + CHIP + SPACING_8 + Draw::width(i_look.fonts.text, MORE_LABEL) +
         SPACING_4 + ICON_SIZE + SPACING_8;
}

// What a square did.
struct Swatch {
  bool clicked = false;
  bool hovered = false;
};

// One square of a color, CONTROL_HEIGHT high so that it lines up with the
// controls of its row when i_height says so. A ring marks the chosen one, or
// the one under the mouse.
Swatch swatch(const UserColor i_color, const bool i_chosen,
              const float i_height, const Look& i_look) {
  ImGui::PushID(
      static_cast<int>(static_cast<size_t>(i_color.shade) * USER_HUE_MAX +
                       i_color.hue));
  const Press press = Draw::press("swatch", ImVec2(SWATCH, i_height));
  ImGui::PopID();
  const float top = press.area.min.y + (i_height - SWATCH) / 2.0F;
  const Rect square{ImVec2(press.area.min.x, top),
                    ImVec2(press.area.max.x, top + SWATCH)};
  Draw::fill(square, Draw::user(i_color), Draw::corner(i_look));
  if (i_chosen || press.hovered) {
    const Rect ring{ImVec2(square.min.x - SPACING_2 - 1.0F,
                           square.min.y - SPACING_2 - 1.0F),
                    ImVec2(square.max.x + SPACING_2 + 1.0F,
                           square.max.y + SPACING_2 + 1.0F)};
    Draw::border(
        ring,
        Draw::color(i_look, i_chosen ? COLOR_TOKEN_FOCUS : COLOR_TOKEN_STRONG),
        Draw::corner(i_look));
  }
  return {press.clicked, press.hovered};
}

// The button that opens the menu. Edged in the focus color while the menu is
// open or the chosen color is in it only.
bool moreButton(const std::optional<UserColor> i_other, const Look& i_look) {
  const Press press =
      Draw::press("more", ImVec2(moreWidth(i_look), CONTROL_HEIGHT));
  const bool open = ImGui::IsPopupOpen("menu");
  ColorToken back = COLOR_TOKEN_RAISED;
  if (open) {
    back = COLOR_TOKEN_SELECTED;
  } else if (press.hovered) {
    back = COLOR_TOKEN_HOVER;
  }
  Draw::fill(press.area, Draw::color(i_look, back), Draw::corner(i_look));
  Draw::border(press.area,
               Draw::color(i_look, open || i_other ? COLOR_TOKEN_FOCUS
                                                   : COLOR_TOKEN_STRONG),
               Draw::corner(i_look));
  float left = press.area.min.x + SPACING_8;
  if (i_other) {
    const float top = press.area.min.y + (CONTROL_HEIGHT - CHIP) / 2.0F;
    Draw::fill({ImVec2(left, top), ImVec2(left + CHIP, top + CHIP)},
               Draw::user(*i_other), Draw::corner(i_look));
    left += CHIP + SPACING_8;
  }
  const float chevron = press.area.max.x - SPACING_8 - ICON_SIZE;
  Draw::text({ImVec2(left, press.area.min.y),
              ImVec2(chevron - SPACING_4, press.area.max.y)},
             {MORE_LABEL, i_look.fonts.text,
              Draw::color(i_look, COLOR_TOKEN_TEXT)});
  Draw::text({ImVec2(chevron, press.area.min.y), press.area.max},
             {ICON_CHEVRON_DOWN, i_look.fonts.text,
              Draw::color(i_look, COLOR_TOKEN_DIM)});
  return press.clicked;
}

// The menu of all 40: a grid of 8 hues across and 5 shades down, the true
// row set apart. Above it the name of the color under the mouse, or of the
// chosen one. The color clicked, if one was.
std::optional<UserColor> menu(const std::optional<UserColor> i_chosen,
                              const Look& i_look) {
  const FontRef small = smallFont(i_look);
  const float gridWidth = HUES * SWATCH + (HUES - 1.0F) * SPACING_8;
  // The header is drawn after the grid, when the square under the mouse is
  // known.
  const ImVec2 header = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(gridWidth, small.size + SPACING_8));

  std::optional<UserColor> clicked;
  std::optional<UserColor> hovered;
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(SPACING_8, GRID_ROW_GAP));
  for (uint8_t shade = 0U; shade < USER_SHADE_MAX; ++shade) {
    if (shade == USER_SHADE_TRUE || shade == USER_SHADE_TRUE + 1U) {
      ImGui::Dummy(ImVec2(gridWidth, SPACING_2));
    }
    for (uint8_t hue = 0U; hue < USER_HUE_MAX; ++hue) {
      if (hue > 0U) {
        ImGui::SameLine();
      }
      const UserColor color{static_cast<UserHue>(hue),
                            static_cast<UserShade>(shade)};
      const Swatch drawn = swatch(color, i_chosen == color, SWATCH, i_look);
      if (drawn.hovered) {
        hovered = color;
      }
      if (drawn.clicked) {
        clicked = color;
      }
    }
  }
  ImGui::PopStyleVar();

  const float headerBottom = header.y + small.size + SPACING_4;
  Draw::text({header, ImVec2(header.x + gridWidth, headerBottom)},
             {MORE_LABEL, small, Draw::color(i_look, COLOR_TOKEN_DIM)});
  if (const std::optional<UserColor> named = hovered ? hovered : i_chosen) {
    const std::string name = UserPalette::label(*named);
    Draw::text({header, ImVec2(header.x + gridWidth, headerBottom)},
               {name, small, Draw::color(i_look, COLOR_TOKEN_TEXT),
                TEXT_ALIGN_RIGHT});
  }
  ImGui::Dummy(ImVec2(gridWidth, SPACING_2));
  const ImVec2 note = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(gridWidth, small.size));
  Draw::text({note, ImVec2(note.x + gridWidth, note.y + small.size)},
             {NOTE, small, Draw::color(i_look, COLOR_TOKEN_FAINT)});
  return clicked;
}

}  // namespace

float ColorPicker::width(const Look& i_look) {
  return HUES * SWATCH + (HUES - 1.0F) * SPACING_8 + SPACING_12 +
         moreWidth(i_look);
}

std::optional<UserColor> ColorPicker::draw(const ColorPickerSpec& i_spec,
                                           const Look& i_look) {
  std::optional<UserColor> clicked;
  ImGui::PushID(i_spec.id);
  ImGui::BeginGroup();
  const ImVec2 at = ImGui::GetCursorScreenPos();
  for (uint8_t hue = 0U; hue < USER_HUE_MAX; ++hue) {
    if (hue > 0U) {
      ImGui::SameLine(0.0F, SPACING_8);
    }
    const UserColor color{static_cast<UserHue>(hue), USER_SHADE_TRUE};
    if (swatch(color, i_spec.chosen == color, CONTROL_HEIGHT, i_look).clicked) {
      clicked = color;
    }
  }
  std::optional<UserColor> other;
  if (i_spec.chosen && i_spec.chosen->shade != USER_SHADE_TRUE) {
    other = i_spec.chosen;
  }
  ImGui::SameLine(0.0F, SPACING_12);
  if (moreButton(other, i_look)) {
    ImGui::OpenPopup("menu");
  }
  ImGui::EndGroup();

  // The menu is a window of its own, so it does not move the next item.
  ImGui::SetNextWindowPos(ImVec2(at.x, at.y + CONTROL_HEIGHT + SPACING_4));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(SPACING_12, SPACING_12));
  ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, Draw::popupCorner(i_look));
  const bool shown = ImGui::BeginPopup("menu");
  ImGui::PopStyleVar(2);
  if (shown) {
    if (const std::optional<UserColor> picked = menu(i_spec.chosen, i_look)) {
      clicked = picked;
      ImGui::CloseCurrentPopup();
    } else if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
  ImGui::PopID();
  return clicked;
}

}  // namespace iv::ui
