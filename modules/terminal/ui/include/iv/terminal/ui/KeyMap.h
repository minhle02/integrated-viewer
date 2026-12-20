#pragma once

#include <imgui.h>

#include <optional>
#include <string>
#include <vector>

#include "iv/terminal/core/Key.h"

namespace iv::terminal {

struct KeyPress {
  Key key = KEY_ENTER;
  Mods mods;
};

// What the keyboard did in the frame drawn now.
struct KeyInput {
  // The keys that are not text, with repeats.
  std::vector<KeyPress> keys;
  // The letters pressed with Ctrl, which a terminal sends as control codes.
  std::vector<std::string> controls;
  // The characters typed, as UTF-8.
  std::string text;
  bool copy = false;
  bool paste = false;
};

// The keyboard, as a terminal takes it.
//
// On macOS Dear ImGui swaps the keys: its Ctrl is the Command key, and its
// Super is the Control key. The terminal wants the real Control key.
class KeyMap {
 public:
  static std::optional<Key> key(const ImGuiKey i_key);

  // The modifiers that the terminal sends: Shift, Alt and the real Control.
  static Mods mods();

  // i_hasSelection: Ctrl+C then copies, outside macOS.
  static KeyInput frame(const bool i_hasSelection);
};

}  // namespace iv::terminal
