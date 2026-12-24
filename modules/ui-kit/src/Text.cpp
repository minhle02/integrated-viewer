#include "iv/ui/Text.h"

#include <algorithm>
#include <memory>

#include "Draw.h"

namespace iv::ui {
namespace {

const FontRef& fontOf(const TextSpec& i_spec, const Look& i_look) {
  if (i_spec.kind == TEXT_KIND_HEADER) {
    return i_look.fonts.header;
  }
  return i_spec.monospace ? i_look.fonts.log : i_look.fonts.text;
}

uint32_t colorOf(const TextKind i_kind, const Look& i_look) {
  if (i_kind == TEXT_KIND_ERROR) {
    return Draw::mark(i_look, MARK_COLOR_RED);
  }
  return Draw::color(
      i_look, i_kind == TEXT_KIND_DIM ? COLOR_TOKEN_DIM : COLOR_TOKEN_TEXT);
}

}  // namespace

float Text::width(const TextSpec& i_spec, const Look& i_look) {
  return Draw::width(fontOf(i_spec, i_look), i_spec.text);
}

void Text::draw(const TextSpec& i_spec, const Look& i_look) {
  const FontRef& font = fontOf(i_spec, i_look);
  const uint32_t color = colorOf(i_spec.kind, i_look);
  if (i_spec.margin > 0.0F) {
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + i_spec.margin);
  }
  if (i_spec.wrap) {
    ImGui::PushFont(font.font, font.size);
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() +
                           ImGui::GetContentRegionAvail().x - i_spec.margin);
    ImGui::TextUnformatted(std::to_address(i_spec.text.begin()),
                           std::to_address(i_spec.text.end()));
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
    ImGui::PopFont();
    return;
  }
  const ImVec2 at = ImGui::GetCursorScreenPos();
  // Room to spare, so that text that just fits is not cut.
  const float room = i_spec.width > 0.0F
                         ? i_spec.width
                         : ImGui::GetContentRegionAvail().x - i_spec.margin;
  const float width =
      std::max(1.0F, std::min(Draw::width(font, i_spec.text) + 1.0F, room));
  ImGui::Dummy(ImVec2(width, CONTROL_HEIGHT));
  Draw::text({at, ImVec2(at.x + width, at.y + CONTROL_HEIGHT)},
             {i_spec.text, font, color});
}

}  // namespace iv::ui
