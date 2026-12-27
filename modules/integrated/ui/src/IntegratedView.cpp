#include "iv/integrated/ui/IntegratedView.h"

#include <imgui.h>

#include <algorithm>
#include <array>

namespace iv::integrated {
namespace {

// The splitters are as thick as the kit makes them.
constexpr float SPLITTER = 4.0F;
// Each widget has a smallest size.
constexpr float SMALLEST_TOP = 160.0F;
constexpr float SMALLEST_BOTTOM = 120.0F;
constexpr float SMALLEST_LOWER_LEFT = 280.0F;
constexpr float SMALLEST_LOWER_RIGHT = 320.0F;

// The child area of each widget, in the order of Widget.
constexpr std::array<const char*, WIDGET_MAX> CHILD_IDS = {
    "scrcpy", "terminal", "logcat", "scrcpy-2"};

constexpr ImGuiWindowFlags WIDGET_FLAGS = static_cast<ImGuiWindowFlags>(
    static_cast<uint32_t>(ImGuiWindowFlags_NoScrollbar) |
    static_cast<uint32_t>(ImGuiWindowFlags_NoScrollWithMouse));

// A child area of the window, in which a widget draws.
void widget(const Widget i_widget, const ImVec2 i_size,
            const Widgets& i_widgets) {
  if (i_widget >= WIDGET_MAX) {
    return;
  }
  ImGui::BeginChild(CHILD_IDS.at(i_widget), i_size, ImGuiChildFlags_None,
                    WIDGET_FLAGS);
  if (const auto& draw = i_widgets.at(i_widget)) {
    draw();
  }
  ImGui::EndChild();
}

}  // namespace

void IntegratedView::draw(const ui::Look& i_look,
                          IntegratedViewMemory& o_memory,
                          const LayoutGrid& i_grid, const Widgets& i_widgets) {
  // The upper half, a splitter, and the lower half.
  const float body = std::max(1.0F, ImGui::GetContentRegionAvail().y);
  const float highestTop =
      std::max(SMALLEST_TOP, body - SPLITTER - SMALLEST_BOTTOM);
  const float top =
      std::clamp(o_memory.topHeight * body, SMALLEST_TOP, highestTop);
  widget(i_grid.top, ImVec2(0.0F, top), i_widgets);
  if (const auto size = ui::Splitter::draw({.id = "top-edge",
                                            .kind = ui::SPLITTER_KIND_STACKED,
                                            .size = top,
                                            .smallest = SMALLEST_TOP,
                                            .largest = highestTop},
                                           i_look, o_memory.topSplitter)) {
    o_memory.topHeight = *size / body;
  }

  // The lower left one alone, with all the width.
  if (!i_grid.lowerRight) {
    widget(i_grid.lowerLeft, ImVec2(0.0F, 0.0F), i_widgets);
    return;
  }

  // The lower two, side by side.
  const float width = std::max(1.0F, ImGui::GetContentRegionAvail().x);
  const float highestLeft =
      std::max(SMALLEST_LOWER_LEFT, width - SPLITTER - SMALLEST_LOWER_RIGHT);
  const float left = std::clamp(o_memory.lowerLeftWidth * width,
                                SMALLEST_LOWER_LEFT, highestLeft);
  widget(i_grid.lowerLeft, ImVec2(left, 0.0F), i_widgets);
  ImGui::SameLine(0.0F, 0.0F);
  if (const auto size = ui::Splitter::draw({.id = "side-edge",
                                            .size = left,
                                            .smallest = SMALLEST_LOWER_LEFT,
                                            .largest = highestLeft},
                                           i_look, o_memory.sideSplitter)) {
    o_memory.lowerLeftWidth = *size / width;
  }
  ImGui::SameLine(0.0F, 0.0F);
  widget(*i_grid.lowerRight, ImVec2(0.0F, 0.0F), i_widgets);
}

}  // namespace iv::integrated
