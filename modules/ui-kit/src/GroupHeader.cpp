#include "iv/ui/GroupHeader.h"

#include <imgui.h>

#include <algorithm>

#include "Draw.h"
#include "iv/ui/Icons.h"
#include "iv/ui/Switch.h"
#include "iv/ui/TextField.h"

namespace iv::ui {
namespace {

constexpr float ICON_BUTTON = 20.0F;

// Named, so that the two texts cannot be swapped unnoticed.
struct IconSpec {
  const char* id;
  const char* icon;
};

// A small button of an icon alone.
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

GroupHeaderResult GroupHeader::draw(const GroupHeaderSpec& i_spec,
                                    const Look& i_look) {
  GroupHeaderResult result;
  ImGui::PushID(i_spec.id);
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const Rect row{at, ImVec2(at.x + width, at.y + CONTROL_HEIGHT)};
  Draw::fill(row, Draw::color(i_look, COLOR_TOKEN_BAR));

  float left = at.x + SPACING_4;
  result.openToggled =
      iconButton({"open", i_spec.open ? ICON_CHEVRON_DOWN : ICON_CHEVRON_RIGHT},
                 ImVec2(left, at.y), i_look);
  left += ICON_BUTTON + SPACING_2;
  ImGui::SetCursorScreenPos(ImVec2(left, at.y));
  result.switched = Switch::draw({.id = "on", .on = i_spec.on}, i_look);
  left += Switch::TRACK_WIDTH + SPACING_8;

  float right = row.max.x - SPACING_4 - ICON_BUTTON;
  result.menuAsked =
      iconButton({"menu", ICON_ELLIPSIS}, ImVec2(right, at.y), i_look);
  right -= ICON_BUTTON;
  result.added = iconButton({"add", ICON_PLUS}, ImVec2(right, at.y), i_look);
  if (!i_spec.note.empty()) {
    const FontRef small{i_look.fonts.text.font, i_look.fonts.header.size};
    const float note = Draw::width(small, i_spec.note) + 1.0F;
    right -= note + SPACING_4;
    Draw::text(
        {ImVec2(right, at.y), ImVec2(right + note, at.y + CONTROL_HEIGHT)},
        {i_spec.note, small, Draw::color(i_look, COLOR_TOKEN_DIM)});
    right -= SPACING_4;
  }

  ImGui::SetCursorScreenPos(ImVec2(left, at.y));
  const float room = std::max(1.0F, right - left);
  if (i_spec.renaming) {
    const TextFieldResult typed = TextField::draw({.id = "name",
                                                   .value = i_spec.renameValue,
                                                   .width = room,
                                                   .focus = i_spec.renameFocus},
                                                  i_look);
    result.renamed = typed.changed;
    result.renameDone = typed.left;
  } else {
    const Press press = Draw::press("label", ImVec2(room, CONTROL_HEIGHT));
    result.openToggled = result.openToggled || press.clicked;
    Draw::text(press.area, {i_spec.label, i_look.fonts.text,
                            Draw::color(i_look, i_spec.on ? COLOR_TOKEN_TEXT
                                                          : COLOR_TOKEN_DIM)});
  }

  Draw::fill({ImVec2(row.min.x, row.max.y - 1.0F), row.max},
             Draw::color(i_look, COLOR_TOKEN_LINE));
  // The next row starts right under this one.
  ImGui::SetCursorScreenPos(at);
  ImGui::Dummy(ImVec2(width, CONTROL_HEIGHT));
  ImGui::PopID();
  return result;
}

}  // namespace iv::ui
