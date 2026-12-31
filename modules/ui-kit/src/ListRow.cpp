#include "iv/ui/ListRow.h"

#include <algorithm>

#include "Draw.h"
#include "iv/ui/Checkbox.h"
#include "iv/ui/Icons.h"

namespace iv::ui {
namespace {

constexpr float MARK = 8.0F;
constexpr float ICON_BUTTON = 20.0F;
constexpr float CHECK_WIDTH = 14.0F;
constexpr float SIGN_WIDTH = 8.0F;
// Around a highlighted label, inside its highlight.
constexpr float LOOK_PADDING = 4.0F;

// Named, so that the two texts cannot be swapped unnoticed.
struct IconSpec {
  const char* id;
  const char* icon;
};

// A small button of an icon alone, at the right of a row.
bool iconButton(const IconSpec& i_spec, const ImVec2& i_at,
                const Look& i_look) {
  ImGui::SetCursorScreenPos(i_at);
  const Press press =
      Draw::press(i_spec.id, ImVec2(ICON_BUTTON, CONTROL_HEIGHT));
  Draw::text(
      {ImVec2(press.area.min.x + SPACING_2, press.area.min.y), press.area.max},
      {i_spec.icon, i_look.fonts.text,
       Draw::color(i_look,
                   press.hovered ? COLOR_TOKEN_TEXT : COLOR_TOKEN_DIM)});
  return press.clicked;
}

}  // namespace

ListRowResult ListRow::draw(const ListRowSpec& i_spec, const Look& i_look) {
  ListRowResult result;
  ImGui::PushID(i_spec.id);
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const Rect row{at, ImVec2(at.x + width, at.y + CONTROL_HEIGHT)};
  const bool off = i_spec.checked == false;

  if (i_spec.selected) {
    Draw::fill(row, Draw::color(i_look, COLOR_TOKEN_SELECTED));
  } else if (!i_spec.disabled && ImGui::IsMouseHoveringRect(row.min, row.max) &&
             ImGui::IsWindowHovered()) {
    Draw::fill(row, Draw::color(i_look, COLOR_TOKEN_HOVER));
  }

  // From the left: the checkbox, the mark, and the label, which takes the
  // clicks. From the right: the buttons.
  float left = at.x + SPACING_8 + i_spec.indent;
  if (i_spec.checked) {
    ImGui::SetCursorScreenPos(ImVec2(left, at.y));
    result.toggled =
        Checkbox::draw({.id = "on", .checked = *i_spec.checked}, i_look);
    left += CHECK_WIDTH + SPACING_8;
  }
  if (!i_spec.sign.empty()) {
    Draw::text(
        {ImVec2(left, at.y),
         ImVec2(left + SIGN_WIDTH + SPACING_4, at.y + CONTROL_HEIGHT)},
        {i_spec.sign, i_look.fonts.log, Draw::color(i_look, COLOR_TOKEN_DIM)});
    left += SIGN_WIDTH + SPACING_8;
  }
  if (i_spec.mark) {
    const float top = at.y + (CONTROL_HEIGHT - MARK) / 2.0F;
    Draw::fill({ImVec2(left, top), ImVec2(left + MARK, top + MARK)},
               Draw::mark(i_look, *i_spec.mark));
    left += MARK + SPACING_8;
  }
  if (!i_spec.prefix.empty()) {
    const float prefix = Draw::width(i_look.fonts.log, i_spec.prefix) + 1.0F;
    Draw::text(
        {ImVec2(left, at.y), ImVec2(left + prefix, at.y + CONTROL_HEIGHT)},
        {i_spec.prefix, i_look.fonts.log,
         Draw::color(i_look,
                     i_spec.disabled ? COLOR_TOKEN_FAINT : COLOR_TOKEN_DIM)});
    left += prefix + SPACING_8;
  }

  float right = row.max.x - SPACING_4;
  if (i_spec.removable) {
    right -= ICON_BUTTON;
    result.removed =
        iconButton({"remove", ICON_X}, ImVec2(right, at.y), i_look);
  }
  if (i_spec.editable) {
    right -= ICON_BUTTON;
    result.edited =
        iconButton({"edit", ICON_PENCIL}, ImVec2(right, at.y), i_look);
  }
  if (i_spec.movable) {
    right -= ICON_BUTTON;
    result.movedDown =
        iconButton({"down", ICON_CHEVRON_DOWN}, ImVec2(right, at.y), i_look);
    right -= ICON_BUTTON;
    result.movedUp =
        iconButton({"up", ICON_CHEVRON_UP}, ImVec2(right, at.y), i_look);
  }

  if (!i_spec.note.empty()) {
    const FontRef small{i_look.fonts.text.font, i_look.fonts.header.size};
    const float note = Draw::width(small, i_spec.note) + 1.0F;
    right -= note + SPACING_4;
    Draw::text(
        {ImVec2(right, at.y), ImVec2(right + note, at.y + CONTROL_HEIGHT)},
        {i_spec.note, small,
         i_spec.noteWrong ? Draw::mark(i_look, MARK_COLOR_RED)
                          : Draw::color(i_look, COLOR_TOKEN_DIM)});
    right -= SPACING_4;
  }

  ImGui::SetCursorScreenPos(ImVec2(left, at.y));
  const Press press = Draw::press(
      "label", ImVec2(std::max(1.0F, right - left), CONTROL_HEIGHT));
  result.clicked = !i_spec.disabled && press.clicked;
  result.opened = !i_spec.disabled && press.hovered &&
                  ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
  ColorToken token = off || i_spec.dim ? COLOR_TOKEN_DIM : COLOR_TOKEN_TEXT;
  if (i_spec.disabled) {
    token = COLOR_TOKEN_FAINT;
  }
  const FontRef font = i_spec.monospace ? i_look.fonts.log : i_look.fonts.text;
  uint32_t ink = Draw::color(i_look, token);
  Rect label = press.area;
  if (i_spec.look) {
    const UserColor color = i_spec.look->color;
    if (i_spec.look->style == USER_COLOR_STYLE_HIGHLIGHT) {
      // The highlight goes behind the words only, inside the label's room.
      label.min.x += LOOK_PADDING;
      const float words =
          std::min(Draw::width(font, i_spec.label) + 1.0F,
                   std::max(0.0F, label.max.x - label.min.x - LOOK_PADDING));
      const float top = at.y + (CONTROL_HEIGHT - font.size) / 2.0F;
      Draw::fill({ImVec2(label.min.x - LOOK_PADDING, top - SPACING_2),
                  ImVec2(label.min.x + words + LOOK_PADDING,
                         top + font.size + SPACING_2)},
                 Draw::user(color), SPACING_2);
      ink = Draw::userInk(color);
    } else {
      ink = Draw::user(color);
    }
  }
  Draw::text(label, {i_spec.label, font, ink});

  Draw::fill({ImVec2(row.min.x, row.max.y - 1.0F), row.max},
             Draw::color(i_look, COLOR_TOKEN_LINE));
  // The next row starts right under this one.
  ImGui::SetCursorScreenPos(at);
  ImGui::Dummy(ImVec2(width, CONTROL_HEIGHT));
  ImGui::PopID();
  return result;
}

}  // namespace iv::ui
