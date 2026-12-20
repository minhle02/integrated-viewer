#include "iv/scrcpy/ui/KeyMap.h"

#include <array>
#include <cstddef>
#include <utility>

namespace iv::scrcpy {
namespace {

struct Pair {
  ImGuiKey key;
  uint32_t keycode;
};

// Android's KeyEvent codes, of the keys that type no character.
constexpr std::array<Pair, 14> PLAIN = {{
    {ImGuiKey_Enter, 66U},
    {ImGuiKey_KeypadEnter, 160U},
    {ImGuiKey_Backspace, 67U},
    {ImGuiKey_Delete, 112U},
    {ImGuiKey_Tab, 61U},
    {ImGuiKey_Escape, 111U},
    {ImGuiKey_UpArrow, 19U},
    {ImGuiKey_DownArrow, 20U},
    {ImGuiKey_LeftArrow, 21U},
    {ImGuiKey_RightArrow, 22U},
    {ImGuiKey_Home, 122U},
    {ImGuiKey_End, 123U},
    {ImGuiKey_PageUp, 92U},
    {ImGuiKey_PageDown, 93U},
}};

constexpr uint32_t KEYCODE_0 = 7U;
constexpr uint32_t KEYCODE_A = 29U;
constexpr uint32_t META_SHIFT = 0x1U;
constexpr uint32_t META_ALT = 0x2U;
constexpr uint32_t META_CTRL = 0x1000U;
constexpr uint32_t META_META = 0x10000U;
constexpr uint32_t LETTERS = 26U;
constexpr uint32_t DIGITS = 10U;

// Every key that Dear ImGui can tell of, which is where to look for those that
// went down or up.
std::vector<ImGuiKey> candidates() {
  std::vector<ImGuiKey> keys;
  keys.reserve(PLAIN.size() + LETTERS + DIGITS);
  for (const Pair& pair : PLAIN) {
    keys.push_back(pair.key);
  }
  for (uint32_t index = 0U; index < LETTERS; ++index) {
    keys.push_back(static_cast<ImGuiKey>(ImGuiKey_A + static_cast<int>(index)));
  }
  for (uint32_t index = 0U; index < DIGITS; ++index) {
    keys.push_back(static_cast<ImGuiKey>(ImGuiKey_0 + static_cast<int>(index)));
  }
  return keys;
}

// The character as UTF-8.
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

std::optional<uint32_t> KeyMap::keycode(const ImGuiKey i_key) {
  for (const Pair& pair : PLAIN) {
    if (pair.key == i_key) {
      return pair.keycode;
    }
  }
  return std::nullopt;
}

std::optional<uint32_t> KeyMap::keycodeWithModifier(const ImGuiKey i_key) {
  if (const auto plain = keycode(i_key)) {
    return plain;
  }
  if (i_key >= ImGuiKey_A && i_key < ImGuiKey_A + static_cast<int>(LETTERS)) {
    return KEYCODE_A + static_cast<uint32_t>(i_key - ImGuiKey_A);
  }
  if (i_key >= ImGuiKey_0 && i_key < ImGuiKey_0 + static_cast<int>(DIGITS)) {
    return KEYCODE_0 + static_cast<uint32_t>(i_key - ImGuiKey_0);
  }
  return std::nullopt;
}

uint32_t KeyMap::meta(const bool i_shift, const bool i_alt, const bool i_ctrl,
                      const bool i_super) {
  return (i_shift ? META_SHIFT : 0U) | (i_alt ? META_ALT : 0U) |
         (i_ctrl ? META_CTRL : 0U) | (i_super ? META_META : 0U);
}

std::vector<Key> KeyMap::pressedKeys() {
  const ImGuiIO& io = ImGui::GetIO();
  const uint32_t meta =
      KeyMap::meta(io.KeyShift, io.KeyAlt, io.KeyCtrl, io.KeySuper);
  const bool shortcut = io.KeyCtrl || io.KeyAlt || io.KeySuper;
  std::vector<Key> keys;
  for (const ImGuiKey key : candidates()) {
    const auto code = shortcut ? keycodeWithModifier(key) : keycode(key);
    if (!code) {
      continue;
    }
    if (ImGui::IsKeyPressed(key, true)) {
      keys.push_back({KEY_ACTION_DOWN, *code, meta});
    }
    if (ImGui::IsKeyReleased(key)) {
      keys.push_back({KEY_ACTION_UP, *code, meta});
    }
  }
  return keys;
}

std::string KeyMap::typedText() {
  std::string text;
  for (const ImWchar character : ImGui::GetIO().InputQueueCharacters) {
    if (character < 0x20U || character == 0x7fU) {
      continue;
    }
    appendUtf8(text, static_cast<uint32_t>(character));
  }
  return text;
}

}  // namespace iv::scrcpy
