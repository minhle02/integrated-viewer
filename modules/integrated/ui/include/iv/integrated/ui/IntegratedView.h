#pragma once

#include <functional>

#include "iv/ui/Look.h"
#include "iv/ui/Splitter.h"

namespace iv::integrated {

// What the window keeps from frame to frame. None of it is app state, and none
// of it is saved.
struct IntegratedViewMemory {
  ui::SplitterMemory topSplitter;
  ui::SplitterMemory sideSplitter;
  float topHeight = 0.52F;      // of the body, as a share
  float terminalWidth = 0.46F;  // of the lower half, as a share
};

// The three widgets. The app gives these. Each fills the current Dear ImGui
// child area, which the view has opened for it.
struct Widgets {
  std::function<void()> scrcpy;
  std::function<void()> terminal;
  std::function<void()> logcat;
};

// The Integrated page, in the current Dear ImGui area: the scrcpy widget on
// top, and under it the terminal and the logcat widget side by side, with a
// splitter between the upper and the lower half and one between the lower two.
class IntegratedView {
 public:
  static void draw(const ui::Look& i_look, IntegratedViewMemory& o_memory,
                   const Widgets& i_widgets);
};

}  // namespace iv::integrated
