#include "iv/ui/TreeRow.h"

#include <algorithm>

#include "Draw.h"
#include "iv/ui/Checkbox.h"
#include "iv/ui/Icons.h"
#include "iv/ui/Tooltip.h"

namespace iv::ui {
namespace {

constexpr float INDENT = 14.0F;
constexpr float ARROW_WIDTH = 16.0F;
constexpr float CHECK_WIDTH = 14.0F;
constexpr float ICON_WIDTH = 16.0F;
constexpr float ICON_BUTTON = 20.0F;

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

TreeRowResult TreeRow::draw(const TreeRowSpec& i_spec, const Look& i_look) {
  TreeRowResult result;
  ImGui::PushID(i_spec.id);
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const Rect row{at, ImVec2(at.x + width, at.y + CONTROL_HEIGHT)};
  const bool folder = i_spec.kind == TREE_ROW_KIND_FOLDER;

  if (i_spec.selected) {
    Draw::fill(row, Draw::color(i_look, COLOR_TOKEN_SELECTED));
  } else if (!i_spec.disabled && ImGui::IsMouseHoveringRect(row.min, row.max) &&
             ImGui::IsWindowHovered()) {
    Draw::fill(row, Draw::color(i_look, COLOR_TOKEN_HOVER));
  }

  // From the left: the arrow, the checkbox, the icon and the label, which
  // takes the clicks. At the right: the note.
  float left = at.x + SPACING_4 + static_cast<float>(i_spec.depth) * INDENT;
  if (folder) {
    ImGui::SetCursorScreenPos(ImVec2(left, at.y));
    const Press arrow =
        Draw::press("arrow", ImVec2(ARROW_WIDTH, CONTROL_HEIGHT));
    Draw::text(arrow.area,
               {i_spec.expanded ? ICON_CHEVRON_DOWN : ICON_CHEVRON_RIGHT,
                i_look.fonts.text,
                Draw::color(i_look, arrow.hovered ? COLOR_TOKEN_TEXT
                                                  : COLOR_TOKEN_DIM)});
    result.expandToggled = arrow.clicked;
  }
  left += ARROW_WIDTH + SPACING_4;
  if (!i_spec.disabled) {
    ImGui::SetCursorScreenPos(ImVec2(left, at.y));
    result.toggled =
        Checkbox::draw({.id = "on", .checked = i_spec.checked}, i_look);
  }
  left += CHECK_WIDTH + SPACING_8;
  Draw::text(
      {ImVec2(left, at.y), ImVec2(left + ICON_WIDTH, at.y + CONTROL_HEIGHT)},
      {folder ? (i_spec.expanded ? ICON_FOLDER_OPEN : ICON_FOLDER)
              : ICON_FILE_TEXT,
       i_look.fonts.text,
       Draw::color(i_look,
                   i_spec.disabled ? COLOR_TOKEN_FAINT : COLOR_TOKEN_DIM)});
  left += ICON_WIDTH + SPACING_4;

  float right = row.max.x - SPACING_4;
  if (i_spec.closable) {
    right -= ICON_BUTTON;
    result.closed = iconButton({"close", ICON_X}, ImVec2(right, at.y), i_look);
  }
  if (i_spec.deletable) {
    right -= ICON_BUTTON;
    result.deleted =
        iconButton({"delete", ICON_TRASH_2}, ImVec2(right, at.y), i_look);
  }
  if (i_spec.refreshable) {
    right -= ICON_BUTTON;
    result.refreshed =
        iconButton({"refresh", ICON_ROTATE_CW}, ImVec2(right, at.y), i_look);
  }
  if (i_spec.openable) {
    right -= ICON_BUTTON;
    result.openPressed =
        iconButton({"open", ICON_SCROLL_TEXT}, ImVec2(right, at.y), i_look);
    Tooltip::show("Open all");
  }
  right -= SPACING_4;
  if (!i_spec.note.empty()) {
    const FontRef small{i_look.fonts.text.font, i_look.fonts.header.size};
    const float note = Draw::width(small, i_spec.note) + 1.0F;
    right -= note;
    Draw::text(
        {ImVec2(right, at.y), ImVec2(right + note, at.y + CONTROL_HEIGHT)},
        {i_spec.note, small, Draw::color(i_look, COLOR_TOKEN_DIM)});
    right -= SPACING_4;
  }

  ImGui::SetCursorScreenPos(ImVec2(left, at.y));
  const Press press = Draw::press(
      "label", ImVec2(std::max(1.0F, right - left), CONTROL_HEIGHT));
  result.clicked = !i_spec.disabled && press.clicked;
  result.opened = !i_spec.disabled && press.hovered &&
                  ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
  Draw::text(press.area,
             {i_spec.label, i_look.fonts.text,
              Draw::color(i_look, i_spec.disabled ? COLOR_TOKEN_FAINT
                                                  : COLOR_TOKEN_TEXT)});

  // The next row starts right under this one.
  ImGui::SetCursorScreenPos(at);
  ImGui::Dummy(ImVec2(width, CONTROL_HEIGHT));
  ImGui::PopID();
  return result;
}

}  // namespace iv::ui
