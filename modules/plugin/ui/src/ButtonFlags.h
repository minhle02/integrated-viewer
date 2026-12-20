#pragma once

// Private to the module: flags of Dear ImGui's buttons come from two enums
// (public and internal), which cannot be joined with | as they are.

#include <imgui.h>

#include <initializer_list>

namespace iv::plugin {

class ButtonFlags {
 public:
  // The flags, joined. Every button of the panel also keeps the focus where it
  // is: a press does not take the focus of the keyboard, or bring the window to
  // the front.
  static ImGuiButtonFlags of(
      const std::initializer_list<ImGuiButtonFlags> i_flags);
};

}  // namespace iv::plugin
