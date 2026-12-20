#include "ButtonFlags.h"

#include <imgui_internal.h>

namespace iv::plugin {

ImGuiButtonFlags ButtonFlags::of(
    const std::initializer_list<ImGuiButtonFlags> i_flags) {
  ImGuiButtonFlags joined =
      ImGuiButtonFlags_NoNavFocus | ImGuiButtonFlags_NoFocus;
  for (const ImGuiButtonFlags flag : i_flags) {
    joined |= flag;
  }
  return joined;
}

}  // namespace iv::plugin
