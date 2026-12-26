#include "iv/ui/RailItem.h"

#include <string>

#include "Draw.h"
#include "iv/ui/TextCut.h"
#include "iv/ui/Tooltip.h"

namespace iv::ui {
namespace {

// Wide enough for a name such as "Integrated".
constexpr float ITEM_WIDTH = 60.0F;
constexpr float ITEM_HEIGHT = RAIL_ITEM_HEIGHT;
// The icon's line, and the name's under it, from the top of the item.
constexpr float ICON_TOP = 8.0F;
constexpr float LABEL_TOP = 28.0F;
constexpr float LINE_HEIGHT = 14.0F;
// The mark of the item that is on, at the left edge of the rail.
constexpr float MARK_WIDTH = 2.0F;
constexpr float MARK_INSET = 10.0F;

// One line of text, in the middle of the item's width.
void centered(const Rect& i_item, const float i_top,
              const std::string_view i_text, const FontRef& i_font,
              const uint32_t i_color) {
  const float width = Draw::width(i_font, i_text);
  const float left = i_item.min.x + (ITEM_WIDTH - width) / 2.0F;
  Draw::text({ImVec2(left, i_item.min.y + i_top),
              ImVec2(i_item.max.x, i_item.min.y + i_top + LINE_HEIGHT)},
             {i_text, i_font, i_color});
}

}  // namespace

bool RailItem::draw(const RailItemSpec& i_spec, const Look& i_look) {
  // The rail's width, with the item in the middle of it.
  const float inset = (RAIL_WIDTH - ITEM_WIDTH) / 2.0F;
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + inset);
  const Press press = Draw::press(i_spec.id, ImVec2(ITEM_WIDTH, ITEM_HEIGHT));
  Tooltip::show(i_spec.tooltip);

  if (i_spec.on) {
    Draw::fill(press.area, Draw::color(i_look, COLOR_TOKEN_RAISED),
               Draw::corner(i_look));
    const float left = press.area.min.x - inset;
    Draw::fill({ImVec2(left, press.area.min.y + MARK_INSET),
                ImVec2(left + MARK_WIDTH, press.area.max.y - MARK_INSET)},
               Draw::color(i_look, COLOR_TOKEN_ACCENT), MARK_WIDTH / 2.0F);
  } else if (press.hovered) {
    Draw::fill(press.area, Draw::color(i_look, COLOR_TOKEN_HOVER),
               Draw::corner(i_look));
  }
  const uint32_t ink = Draw::color(
      i_look, i_spec.on || press.hovered ? COLOR_TOKEN_TEXT : COLOR_TOKEN_DIM);
  centered(press.area, ICON_TOP, i_spec.icon, i_look.fonts.text, ink);
  // A name that is wider than the item ends with dots.
  const CutText cut =
      TextCut::fit(i_look.fonts.header, i_spec.label, ITEM_WIDTH);
  if (cut.cut) {
    centered(press.area, LABEL_TOP,
             std::string(i_spec.label.substr(0U, cut.length)) + TextCut::DOTS,
             i_look.fonts.header, ink);
  } else {
    centered(press.area, LABEL_TOP, i_spec.label, i_look.fonts.header, ink);
  }
  return press.clicked;
}

}  // namespace iv::ui
