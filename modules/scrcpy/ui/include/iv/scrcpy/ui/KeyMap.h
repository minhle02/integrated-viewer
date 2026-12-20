#pragma once

#include <imgui.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "iv/scrcpy/app/MirrorMsg.h"

namespace iv::scrcpy {

// The keyboard, as the device takes it.
class KeyMap {
 public:
  // The key code of Android for a key of Dear ImGui, if the device has one. A
  // key that types a character is not here: its character goes as text.
  static std::optional<uint32_t> keycode(ImGuiKey i_key);

  // As keys that change nothing by themselves, with Ctrl or Alt, the letters
  // and digits count: they type no character then.
  static std::optional<uint32_t> keycodeWithModifier(ImGuiKey i_key);

  // Android's meta state for the modifiers held: shift, alt, ctrl and meta.
  static uint32_t meta(bool i_shift, bool i_alt, bool i_ctrl, bool i_super);

  // The keys that went down or up in the frame drawn now, as messages.
  static std::vector<Key> pressedKeys();

  // The characters typed in the frame drawn now, as UTF-8. Control characters
  // are left out.
  static std::string typedText();
};

}  // namespace iv::scrcpy
