#pragma once

#include <cstdint>

namespace iv::terminal {

// The keys that are not text, and that a terminal sends as a code.
enum Key : uint8_t {
  KEY_ENTER = 0,
  KEY_TAB,
  KEY_BACKSPACE,
  KEY_ESCAPE,
  KEY_UP,
  KEY_DOWN,
  KEY_LEFT,
  KEY_RIGHT,
  KEY_INSERT,
  KEY_DELETE,
  KEY_HOME,
  KEY_END,
  KEY_PAGE_UP,
  KEY_PAGE_DOWN,
  KEY_F1,
  KEY_F2,
  KEY_F3,
  KEY_F4,
  KEY_F5,
  KEY_F6,
  KEY_F7,
  KEY_F8,
  KEY_F9,
  KEY_F10,
  KEY_F11,
  KEY_F12,
  KEY_MAX,
};

struct Mods {
  bool shift = false;
  bool alt = false;
  bool ctrl = false;
};

}  // namespace iv::terminal
