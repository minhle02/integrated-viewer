#pragma once

#include <array>
#include <functional>

#include "iv/integrated/app/IntegratedState.h"
#include "iv/ui/Look.h"
#include "iv/ui/Splitter.h"

namespace iv::integrated {

// What the window keeps from frame to frame. None of it is app state, and none
// of it is saved.
struct IntegratedViewMemory {
  ui::SplitterMemory topSplitter;
  ui::SplitterMemory sideSplitter;
  float topHeight = 0.52F;  // of the body, as a share
  float lowerLeftWidth =
      0.46F;  // the lower left, of the lower half, as a share
};

// The widgets, in the order of Widget. The app gives these. Each fills the
// current Dear ImGui child area, which the view has opened for it.
using Widgets = std::array<std::function<void()>, WIDGET_MAX>;

// The Integrated page, in the current Dear ImGui area: the widgets of a
// layout. One is on top, and two are side by side under it, with a splitter
// between the upper and the lower half and one between the lower two. The
// child area of each widget is named after the widget, so that each keeps
// what Dear ImGui keeps for it when the layout changes.
class IntegratedView {
 public:
  static void draw(const ui::Look& i_look, IntegratedViewMemory& o_memory,
                   const LayoutGrid& i_grid, const Widgets& i_widgets);
};

}  // namespace iv::integrated
