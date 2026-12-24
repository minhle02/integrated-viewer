#pragma once

namespace iv::ui {

// A window of Dear ImGui over the whole of the main viewport: no title, no
// border, no padding, and it does not move. An app draws all of its view in
// one.
class FullWindow {
 public:
  // i_id names the window. Each begin needs an end.
  static void begin(const char* i_id);
  static void end();
};

}  // namespace iv::ui
