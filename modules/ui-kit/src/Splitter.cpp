#include "iv/ui/Splitter.h"

#include <algorithm>

#include "Draw.h"

namespace iv::ui {
namespace {

constexpr float THICKNESS = 4.0F;

}  // namespace

std::optional<float> Splitter::draw(const SplitterSpec& i_spec,
                                    const Look& i_look,
                                    SplitterMemory& o_memory) {
  const bool side = i_spec.kind == SPLITTER_KIND_SIDE_BY_SIDE;
  const ImVec2 space = ImGui::GetContentRegionAvail();
  const ImVec2 size =
      side ? ImVec2(THICKNESS, space.y) : ImVec2(space.x, THICKNESS);
  const Press press = Draw::press(i_spec.id, size);
  if (press.hovered || press.held) {
    ImGui::SetMouseCursor(side ? ImGuiMouseCursor_ResizeEW
                               : ImGuiMouseCursor_ResizeNS);
  }
  Draw::fill(press.area, Draw::color(i_look, press.hovered || press.held
                                                 ? COLOR_TOKEN_FOCUS
                                                 : COLOR_TOKEN_STRONG));
  if (!press.held) {
    o_memory.start.reset();
    return std::nullopt;
  }
  if (!o_memory.start) {
    o_memory.start = i_spec.size;
  }
  // From where it began, so that going past a limit and back does not drift.
  const ImVec2 moved = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0F);
  const float along = side ? moved.x : moved.y;
  const float wanted = *o_memory.start + (i_spec.sizesNext ? -along : along);
  return std::clamp(wanted, i_spec.smallest,
                    std::max(i_spec.smallest, i_spec.largest));
}

}  // namespace iv::ui
