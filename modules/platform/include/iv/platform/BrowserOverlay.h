#pragma once

#include <span>
#include <string>

#include "iv/platform/BrowserVideo.h"

namespace iv::platform {

// The canvases of the plugins' shapes: one over the canvas of each video,
// named iv-overlay-<n> as the video is iv-video-<n>. Each has the place, the
// size and the holes of its video's canvas: BrowserVideo's place and hide move
// it too, and it goes with the video. Web only.
class BrowserOverlay {
 public:
  // Draws i_numbers, the list of plugin::OverlayCommands, over i_video, in
  // place of what its canvas showed. i_texts are the strings that the list
  // names. Any thread, but the UI thread calls it. It waits for the main
  // thread.
  static void draw(const BrowserVideo& i_video,
                   std::span<const double> i_numbers,
                   std::span<const std::string> i_texts);
};

}  // namespace iv::platform
