#pragma once

#include <functional>
#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

struct SidePanelSpec {
  const char* id = "panel";
  float width = 240.0F;
  // 0 takes the height there is.
  float height = 0.0F;
};

// A panel beside the main view, divided into sections.
class SidePanel {
 public:
  static void begin(const SidePanelSpec& i_spec, const Look& i_look);

  // The header of a section. i_controls draws what stands after the title on
  // its line, if anything, with ImGui::SameLine() between them.
  static void header(const std::string_view i_title, const Look& i_look,
                     const std::function<void()>& i_controls = {});

  static void end();
};

}  // namespace iv::ui
