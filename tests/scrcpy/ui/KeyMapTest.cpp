#include <imgui.h>

#include <catch2/catch_test_macros.hpp>

#include "iv/scrcpy/ui/KeyMap.h"

namespace iv::scrcpy {

TEST_CASE("KeyMap: keys that type no character have an Android key code") {
  CHECK(KeyMap::keycode(ImGuiKey_Enter) == 66U);
  CHECK(KeyMap::keycode(ImGuiKey_Backspace) == 67U);
  CHECK(KeyMap::keycode(ImGuiKey_Delete) == 112U);
  CHECK(KeyMap::keycode(ImGuiKey_Tab) == 61U);
  CHECK(KeyMap::keycode(ImGuiKey_Escape) == 111U);
  CHECK(KeyMap::keycode(ImGuiKey_UpArrow) == 19U);
  CHECK(KeyMap::keycode(ImGuiKey_DownArrow) == 20U);
  CHECK(KeyMap::keycode(ImGuiKey_LeftArrow) == 21U);
  CHECK(KeyMap::keycode(ImGuiKey_RightArrow) == 22U);
}

TEST_CASE("KeyMap: a key that types a character goes as text, not as a key") {
  CHECK_FALSE(KeyMap::keycode(ImGuiKey_A));
  CHECK_FALSE(KeyMap::keycode(ImGuiKey_5));
  CHECK_FALSE(KeyMap::keycode(ImGuiKey_Space));
}

TEST_CASE("KeyMap: with Ctrl or Alt the letters and digits are keys") {
  CHECK(KeyMap::keycodeWithModifier(ImGuiKey_A) == 29U);
  CHECK(KeyMap::keycodeWithModifier(ImGuiKey_Z) == 54U);
  CHECK(KeyMap::keycodeWithModifier(ImGuiKey_0) == 7U);
  CHECK(KeyMap::keycodeWithModifier(ImGuiKey_9) == 16U);
  CHECK(KeyMap::keycodeWithModifier(ImGuiKey_Enter) == 66U);
  CHECK_FALSE(KeyMap::keycodeWithModifier(ImGuiKey_F1));
}

TEST_CASE("KeyMap: the meta state is Android's bits") {
  CHECK(KeyMap::meta(false, false, false, false) == 0U);
  CHECK(KeyMap::meta(true, false, false, false) == 0x1U);
  CHECK(KeyMap::meta(false, true, false, false) == 0x2U);
  CHECK(KeyMap::meta(false, false, true, false) == 0x1000U);
  CHECK(KeyMap::meta(false, false, false, true) == 0x10000U);
  CHECK(KeyMap::meta(true, true, true, true) == 0x11003U);
}

TEST_CASE("KeyMap: typed characters are UTF-8, and control characters go") {
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.BackendFlags = ImGuiBackendFlags_RendererHasTextures;
  io.DisplaySize = ImVec2(100.0F, 100.0F);
  io.Fonts->AddFontDefault();
  io.AddInputCharacter('a');
  io.AddInputCharacter(0x0aU);
  io.AddInputCharacter(0xe9U);    // two bytes
  io.AddInputCharacter(0xc548U);  // three bytes
  io.DeltaTime = 1.0F / 60.0F;
  ImGui::NewFrame();
  CHECK(KeyMap::typedText() == "a\xc3\xa9\xec\x95\x88");
  ImGui::EndFrame();
  ImGui::DestroyContext();
}

}  // namespace iv::scrcpy
