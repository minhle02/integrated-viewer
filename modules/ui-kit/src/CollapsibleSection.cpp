#include "iv/ui/CollapsibleSection.h"

#include <algorithm>

#include "Draw.h"
#include "iv/ui/Icons.h"

namespace iv::ui {
namespace {

constexpr float HEIGHT = CONTROL_HEIGHT + SPACING_4;
constexpr float ARROW_WIDTH = 16.0F;

}  // namespace

bool CollapsibleSection::header(const CollapsibleSectionSpec& i_spec,
                                const Look& i_look) {
  const float width = std::max(1.0F, ImGui::GetContentRegionAvail().x);
  const Press press = Draw::press(i_spec.id, ImVec2(width, HEIGHT));
  const Rect& area = press.area;
  Draw::fill(area, Draw::color(i_look, press.hovered ? COLOR_TOKEN_HOVER
                                                     : COLOR_TOKEN_PANEL));
  float left = area.min.x + SPACING_4;
  Draw::text({ImVec2(left, area.min.y), ImVec2(left + ARROW_WIDTH, area.max.y)},
             {i_spec.open ? ICON_CHEVRON_DOWN : ICON_CHEVRON_RIGHT,
              i_look.fonts.text, Draw::color(i_look, COLOR_TOKEN_DIM)});
  left += ARROW_WIDTH + SPACING_4;
  float right = area.max.x - SPACING_8;
  if (!i_spec.note.empty()) {
    const FontRef small{i_look.fonts.text.font, i_look.fonts.header.size};
    const float note = Draw::width(small, i_spec.note) + 1.0F;
    Draw::text({ImVec2(right - note, area.min.y), ImVec2(right, area.max.y)},
               {i_spec.note, small,
                i_spec.wrong ? Draw::mark(i_look, MARK_COLOR_RED)
                             : Draw::color(i_look, COLOR_TOKEN_DIM)});
    right -= note + SPACING_4;
  }
  Draw::text(
      {ImVec2(left, area.min.y),
       ImVec2(std::max(left + 1.0F, right), area.max.y)},
      {i_spec.title, i_look.fonts.text, Draw::color(i_look, COLOR_TOKEN_TEXT)});
  return press.clicked;
}

}  // namespace iv::ui
