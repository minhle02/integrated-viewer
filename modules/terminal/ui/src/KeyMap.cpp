#include "iv/terminal/ui/KeyMap.h"

#include <array>
#include <cstdint>

namespace iv::terminal {
namespace {

struct Pair {
  ImGuiKey imgui;
  Key key;
};

constexpr std::array<Pair, 27> KEYS = {{
    {ImGuiKey_Enter, KEY_ENTER},
    {ImGuiKey_KeypadEnter, KEY_ENTER},
    {ImGuiKey_Tab, KEY_TAB},
    {ImGuiKey_Backspace, KEY_BACKSPACE},
    {ImGuiKey_Escape, KEY_ESCAPE},
    {ImGuiKey_UpArrow, KEY_UP},
    {ImGuiKey_DownArrow, KEY_DOWN},
    {ImGuiKey_LeftArrow, KEY_LEFT},
    {ImGuiKey_RightArrow, KEY_RIGHT},
    {ImGuiKey_Insert, KEY_INSERT},
    {ImGuiKey_Delete, KEY_DELETE},
    {ImGuiKey_Home, KEY_HOME},
    {ImGuiKey_End, KEY_END},
    {ImGuiKey_PageUp, KEY_PAGE_UP},
    {ImGuiKey_PageDown, KEY_PAGE_DOWN},
    {ImGuiKey_F1, KEY_F1},
    {ImGuiKey_F2, KEY_F2},
    {ImGuiKey_F3, KEY_F3},
    {ImGuiKey_F4, KEY_F4},
    {ImGuiKey_F5, KEY_F5},
    {ImGuiKey_F6, KEY_F6},
    {ImGuiKey_F7, KEY_F7},
    {ImGuiKey_F8, KEY_F8},
    {ImGuiKey_F9, KEY_F9},
    {ImGuiKey_F10, KEY_F10},
    {ImGuiKey_F11, KEY_F11},
    {ImGuiKey_F12, KEY_F12},
}};

constexpr uint32_t LETTERS = 26U;

void appendUtf8(std::string& o_text, const uint32_t i_character) {
  if (i_character < 0x80U) {
    o_text.push_back(static_cast<char>(i_character));
  } else if (i_character < 0x800U) {
    o_text.push_back(static_cast<char>(0xc0U | (i_character >> 6U)));
    o_text.push_back(static_cast<char>(0x80U | (i_character & 0x3fU)));
  } else if (i_character < 0x10000U) {
    o_text.push_back(static_cast<char>(0xe0U | (i_character >> 12U)));
    o_text.push_back(static_cast<char>(0x80U | ((i_character >> 6U) & 0x3fU)));
    o_text.push_back(static_cast<char>(0x80U | (i_character & 0x3fU)));
  } else {
    o_text.push_back(static_cast<char>(0xf0U | (i_character >> 18U)));
    o_text.push_back(static_cast<char>(0x80U | ((i_character >> 12U) & 0x3fU)));
    o_text.push_back(static_cast<char>(0x80U | ((i_character >> 6U) & 0x3fU)));
    o_text.push_back(static_cast<char>(0x80U | (i_character & 0x3fU)));
  }
}

}  // namespace

std::optional<Key> KeyMap::key(const ImGuiKey i_key) {
  for (const Pair& pair : KEYS) {
    if (pair.imgui == i_key) {
      return pair.key;
    }
  }
  return std::nullopt;
}

Mods KeyMap::mods() {
  const ImGuiIO& io = ImGui::GetIO();
  const bool control = io.ConfigMacOSXBehaviors ? io.KeySuper : io.KeyCtrl;
  return {.shift = io.KeyShift, .alt = io.KeyAlt, .ctrl = control};
}

KeyInput KeyMap::frame(const bool i_hasSelection) {
  const ImGuiIO& io = ImGui::GetIO();
  const Mods held = mods();
  // The key that copies and pastes: Command on macOS, Ctrl elsewhere.
  const bool primary = io.KeyCtrl;
  KeyInput input;

  const bool letterC = ImGui::IsKeyPressed(ImGuiKey_C, true);
  const bool letterV = ImGui::IsKeyPressed(ImGuiKey_V, true);
  bool taken = false;  // a letter that copy or paste used
  if (io.ConfigMacOSXBehaviors) {
    input.copy = primary && letterC;
    input.paste = primary && letterV;
  } else {
    input.copy = primary && letterC && (held.shift || i_hasSelection);
    input.paste = primary && letterV;
  }
  // Shift+Insert pastes too, on every system but macOS, which has no Insert.
  const bool shiftInsert = !io.ConfigMacOSXBehaviors && held.shift &&
                           !held.ctrl && !held.alt &&
                           ImGui::IsKeyPressed(ImGuiKey_Insert, true);
  input.paste = input.paste || shiftInsert;
  taken = input.copy || input.paste;

  for (const Pair& pair : KEYS) {
    if (shiftInsert && pair.imgui == ImGuiKey_Insert) {
      continue;
    }
    if (ImGui::IsKeyPressed(pair.imgui, true)) {
      input.keys.push_back({pair.key, held});
    }
  }
  if (held.ctrl) {
    for (uint32_t index = 0U; index < LETTERS; ++index) {
      const auto imgui =
          static_cast<ImGuiKey>(ImGuiKey_A + static_cast<int>(index));
      if (taken && (imgui == ImGuiKey_C || imgui == ImGuiKey_V)) {
        continue;
      }
      if (ImGui::IsKeyPressed(imgui, true)) {
        input.controls.emplace_back(1U, static_cast<char>('a' + index));
      }
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Space, true)) {
      input.controls.emplace_back(" ");
    }
    return input;
  }
  for (const ImWchar character : io.InputQueueCharacters) {
    if (character < 0x20U || character == 0x7fU) {
      continue;
    }
    appendUtf8(input.text, static_cast<uint32_t>(character));
  }
  return input;
}

}  // namespace iv::terminal
