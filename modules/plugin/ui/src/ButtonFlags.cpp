#include "ButtonFlags.h"

#include <imgui_internal.h>

#include <cstdint>

namespace iv::plugin {

ImGuiButtonFlags ButtonFlags::of(
    const std::initializer_list<ImGuiButtonFlags> i_flags) {
  uint32_t joined = static_cast<uint32_t>(ImGuiButtonFlags_NoNavFocus) |
                    static_cast<uint32_t>(ImGuiButtonFlags_NoFocus);
  for (const ImGuiButtonFlags flag : i_flags) {
    joined |= static_cast<uint32_t>(flag);
  }
  return static_cast<ImGuiButtonFlags>(joined);
}

}  // namespace iv::plugin
