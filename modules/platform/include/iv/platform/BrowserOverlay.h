#pragma once

#include <span>
#include <string>

namespace iv::platform {

// The canvas of the plugins' shapes, over the video's canvas. Web only. It has
// the place, the size and the holes of the video's canvas: BrowserVideo's
// place and hide move it too.
class BrowserOverlay {
 public:
  // Draws i_numbers, the list of plugin::OverlayCommands, in place of what the
  // canvas showed. i_texts are the strings that the list names. Any thread,
  // but the UI thread calls it. It waits for the main thread.
  static void draw(std::span<const double> i_numbers,
                   std::span<const std::string> i_texts);
};

}  // namespace iv::platform
