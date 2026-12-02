#include "iv/ui/Progress.h"

#include <algorithm>

#include "Draw.h"

namespace iv::ui {
namespace {

constexpr float THICKNESS = 4.0F;

}  // namespace

void Progress::draw(const ProgressSpec& i_spec, const Look& i_look) {
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float top = at.y + (i_spec.height - THICKNESS) / 2.0F;
  const auto done = static_cast<float>(std::clamp(i_spec.done, 0.0, 1.0));
  Draw::fill({ImVec2(at.x, top), ImVec2(at.x + i_spec.width, top + THICKNESS)},
             Draw::color(i_look, COLOR_TOKEN_LINE));
  Draw::fill(
      {ImVec2(at.x, top), ImVec2(at.x + i_spec.width * done, top + THICKNESS)},
      Draw::color(i_look, COLOR_TOKEN_ACCENT));
  ImGui::Dummy(ImVec2(i_spec.width, i_spec.height));
}

}  // namespace iv::ui
