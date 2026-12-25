#include "iv/ui/Dropdown.h"

#include <imgui.h>

#include <algorithm>
#include <cstdint>

#include "Draw.h"
#include "iv/ui/Icons.h"

namespace iv::ui {
namespace {

// The button that opens the list.
bool button(const DropdownSpec& i_spec, const Look& i_look) {
  ImGui::BeginDisabled(i_spec.disabled);
  const Press press =
      Draw::press("button", ImVec2(i_spec.width, CONTROL_HEIGHT));
  ImGui::EndDisabled();

  const bool open = ImGui::IsPopupOpen("list");
  ColorToken back = COLOR_TOKEN_RAISED;
  if (open) {
    back = COLOR_TOKEN_SELECTED;
  } else if (press.hovered && !i_spec.disabled) {
    back = COLOR_TOKEN_HOVER;
  }
  Draw::fill(press.area, Draw::color(i_look, back), Draw::corner(i_look));
  Draw::border(
      press.area,
      Draw::color(i_look, open ? COLOR_TOKEN_FOCUS : COLOR_TOKEN_STRONG),
      Draw::corner(i_look));

  uint32_t ink = Draw::color(i_look, COLOR_TOKEN_TEXT);
  if (i_spec.wrong) {
    ink = Draw::mark(i_look, MARK_COLOR_RED);
  } else if (i_spec.disabled) {
    // Still read, such as the device a stream comes from.
    ink = Draw::color(i_look, COLOR_TOKEN_DIM);
  }
  float left = press.area.min.x + SPACING_8;
  if (!i_spec.icon.empty()) {
    const float width = Draw::width(i_look.fonts.text, i_spec.icon);
    Draw::text({ImVec2(left, press.area.min.y),
                ImVec2(left + width + 1.0F, press.area.max.y)},
               {i_spec.icon, i_look.fonts.text, ink});
    left += width + SPACING_4 + SPACING_2;
  }
  if (!i_spec.prefix.empty()) {
    const float width = Draw::width(i_look.fonts.text, i_spec.prefix);
    Draw::text({ImVec2(left, press.area.min.y),
                ImVec2(left + width + 1.0F, press.area.max.y)},
               {i_spec.prefix, i_look.fonts.text,
                Draw::color(i_look, i_spec.disabled ? COLOR_TOKEN_FAINT
                                                    : COLOR_TOKEN_DIM)});
    left += width + SPACING_4;
  }
  const float chevron = press.area.max.x - SPACING_8 - ICON_SIZE;
  Draw::text({ImVec2(left, press.area.min.y),
              ImVec2(chevron - SPACING_4, press.area.max.y)},
             {i_spec.label, i_look.fonts.text, ink});
  Draw::text({ImVec2(chevron, press.area.min.y),
              ImVec2(press.area.max.x, press.area.max.y)},
             {ICON_CHEVRON_DOWN, i_look.fonts.text,
              Draw::color(i_look, COLOR_TOKEN_DIM)});
  return press.clicked;
}

constexpr float CHIP_HEIGHT = 16.0F;
constexpr float CHIP_PADDING = 6.0F;
// A dimmed chip shows this part of its ink.
constexpr uint32_t DIMMED_NUMERATOR = 3U;
constexpr uint32_t DIMMED_DENOMINATOR = 4U;
constexpr uint32_t ALPHA_SHIFT = 24U;
constexpr uint32_t COLOR_MASK = 0x00FFFFFFU;

FontRef smallFont(const Look& i_look) {
  return {i_look.fonts.text.font, i_look.fonts.header.size};
}

// The color with less of its alpha.
uint32_t dimmed(const uint32_t i_color) {
  const uint32_t alpha =
      (i_color >> ALPHA_SHIFT) * DIMMED_NUMERATOR / DIMMED_DENOMINATOR;
  return (alpha << ALPHA_SHIFT) | (i_color & COLOR_MASK);
}

// The chip of an option, at the right end of the row. Its width.
float chip(const DropdownOption& i_option, const Rect& i_row,
           const Look& i_look) {
  const FontRef font = smallFont(i_look);
  const float width = Draw::width(font, i_option.chip) + CHIP_PADDING * 2.0F;
  const float top =
      i_row.min.y + (i_row.max.y - i_row.min.y - CHIP_HEIGHT) / 2.0F;
  const Rect area{ImVec2(i_row.max.x - width, top),
                  ImVec2(i_row.max.x, top + CHIP_HEIGHT)};
  uint32_t back = Draw::color(i_look, COLOR_TOKEN_LINE);
  uint32_t ink = Draw::color(i_look, COLOR_TOKEN_DIM);
  if (i_option.chipStrong) {
    back = Draw::color(i_look, COLOR_TOKEN_ACCENT);
    ink = Draw::color(i_look, COLOR_TOKEN_ON_ACCENT);
  } else {
    back = dimmed(back);
    ink = dimmed(ink);
  }
  Draw::fill(area, back, Draw::corner(i_look));
  Draw::text({ImVec2(area.min.x + CHIP_PADDING, area.min.y),
              ImVec2(area.max.x - CHIP_PADDING, area.max.y)},
             {i_option.chip, font, ink});
  return width;
}

// One line of the list. Whether it was chosen.
bool option(const DropdownOption& i_option, const bool i_chosen,
            const DropdownSpec& i_spec, const Look& i_look) {
  const float width = std::max(i_spec.width, i_spec.listWidth);
  const Press press = Draw::press("option", ImVec2(width, CONTROL_HEIGHT));
  const bool usable = !i_option.disabled;
  if (i_chosen) {
    Draw::fill(press.area, Draw::color(i_look, COLOR_TOKEN_SELECTED));
  } else if (usable && press.hovered) {
    Draw::fill(press.area, Draw::color(i_look, COLOR_TOKEN_HOVER));
  }
  Rect inside{ImVec2(press.area.min.x + SPACING_12, press.area.min.y),
              ImVec2(press.area.max.x - SPACING_12, press.area.max.y)};
  // A row with a check box starts closer to the edge, as the box is its edge.
  if (i_option.checked) {
    inside.min.x = press.area.min.x + SPACING_8;
    const float top =
        press.area.min.y + (CONTROL_HEIGHT - Draw::CHECK_BOX) / 2.0F;
    Draw::checkBox(ImVec2(inside.min.x, top), CONTROL_HEIGHT, *i_option.checked,
                   usable && press.hovered, i_look);
    inside.min.x += Draw::CHECK_BOX + SPACING_8;
  }
  const FontRef font = i_spec.monospace ? i_look.fonts.log : i_look.fonts.text;
  Rect room = inside;
  if (!i_option.chip.empty()) {
    room.max.x -= chip(i_option, inside, i_look) + SPACING_8;
  }
  ColorToken ink = COLOR_TOKEN_TEXT;
  if (!usable) {
    ink = COLOR_TOKEN_FAINT;
  } else if (i_option.checked == false) {
    ink = COLOR_TOKEN_DIM;
  }
  Draw::text(room, {.text = i_option.label,
                    .font = font,
                    .color = Draw::color(i_look, ink),
                    .slanted = i_option.italic});
  if (!i_option.note.empty()) {
    Draw::text(room, {i_option.note, smallFont(i_look),
                      Draw::color(i_look, COLOR_TOKEN_DIM), TEXT_ALIGN_RIGHT});
  }
  return usable && press.clicked;
}

// The line between two groups of options, with a little space above and
// below.
void groupLine(const DropdownSpec& i_spec, const Look& i_look) {
  const float width = std::max(i_spec.width, i_spec.listWidth);
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float middle = at.y + SPACING_4;
  Draw::fill({ImVec2(at.x, middle), ImVec2(at.x + width, middle + 1.0F)},
             Draw::color(i_look, COLOR_TOKEN_LINE));
  ImGui::Dummy(ImVec2(width, SPACING_8 + 1.0F));
}

std::optional<size_t> list(const DropdownSpec& i_spec, const Look& i_look) {
  std::optional<size_t> clicked;
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0F, 0.0F));
  if (i_spec.options.empty()) {
    const float width = std::max(i_spec.width, i_spec.listWidth);
    const Press space = Draw::press("none", ImVec2(width, CONTROL_HEIGHT));
    Draw::text({ImVec2(space.area.min.x + SPACING_12, space.area.min.y),
                space.area.max},
               {i_spec.empty, i_look.fonts.text,
                Draw::color(i_look, COLOR_TOKEN_DIM)});
  }
  for (size_t index = 0U; index < i_spec.options.size(); ++index) {
    if (index > 0U && i_spec.options[index].groupStart) {
      groupLine(i_spec, i_look);
    }
    ImGui::PushID(static_cast<int>(index));
    if (option(i_spec.options[index], i_spec.chosen == index, i_spec, i_look)) {
      clicked = index;
    }
    ImGui::PopID();
  }
  ImGui::PopStyleVar();
  return clicked;
}

}  // namespace

std::optional<size_t> Dropdown::draw(const DropdownSpec& i_spec,
                                     const Look& i_look) {
  ImGui::PushID(i_spec.id);
  const ImVec2 at = ImGui::GetCursorScreenPos();
  if (button(i_spec, i_look)) {
    ImGui::OpenPopup("list");
  }
  // The popup is a window of its own, so it must not move the next item.
  ImGui::SetNextWindowPos(ImVec2(at.x, at.y + CONTROL_HEIGHT + SPACING_2));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, SPACING_4));
  ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, Draw::popupCorner(i_look));
  const bool shown = ImGui::BeginPopup("list");
  ImGui::PopStyleVar(2);
  std::optional<size_t> clicked;
  if (shown) {
    clicked = list(i_spec, i_look);
    if ((clicked && !i_spec.staysOpen) || i_spec.disabled ||
        ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
  ImGui::PopID();
  return clicked;
}

}  // namespace iv::ui
