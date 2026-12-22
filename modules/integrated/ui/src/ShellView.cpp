#include "iv/integrated/ui/ShellView.h"

#include <imgui.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "iv/integrated/ui/ChangeDeviceDialog.h"
#include "iv/integrated/ui/DeviceBar.h"
#include "iv/integrated/ui/Rail.h"

namespace iv::integrated {
namespace {

constexpr ImGuiWindowFlags PAGE_FLAGS =
    static_cast<ImGuiWindowFlags>(ImGuiWindowFlags_NoScrollbar) |
    static_cast<ImGuiWindowFlags>(ImGuiWindowFlags_NoScrollWithMouse);

// Ctrl+1 and Ctrl+2. On macOS Dear ImGui reports ⌘ as Ctrl.
void pageKeys(const IntegratedState& i_state,
              const mvu::Dispatch<IntegratedMsg>& i_dispatch) {
  if (!ImGui::GetIO().KeyCtrl) {
    return;
  }
  // A dialog takes all the keys while it is there.
  if (ImGui::IsPopupOpen(
          "", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
    return;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_1, false) &&
      i_state.page != PAGE_INTEGRATED) {
    i_dispatch.send(PagePicked{PAGE_INTEGRATED});
  } else if (ImGui::IsKeyPressed(ImGuiKey_2, false) &&
             i_state.page != PAGE_LOGCAT) {
    i_dispatch.send(PagePicked{PAGE_LOGCAT});
  }
}

// Opens the window over the whole of the main viewport.
void beginFullWindow() {
  const ImGuiViewport& viewport = *ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(viewport.WorkPos);
  ImGui::SetNextWindowSize(viewport.WorkSize);
  const auto flags = static_cast<ImGuiWindowFlags>(
      static_cast<uint32_t>(ImGuiWindowFlags_NoDecoration) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoMove) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoSavedSettings) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoBringToFrontOnFocus));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0F);
  ImGui::Begin("integrated", nullptr, flags);
  ImGui::PopStyleVar(2);
  // The parts meet without gaps.
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0F, 0.0F));
}

void endFullWindow() {
  ImGui::PopStyleVar();
  ImGui::End();
}

}  // namespace

ui::ThemeMode ShellView::modeOf(const ThemeChoice i_choice,
                                const bool i_systemPrefersDark) {
  if (i_choice == THEME_CHOICE_DARK) {
    return ui::THEME_MODE_DARK;
  }
  if (i_choice == THEME_CHOICE_LIGHT) {
    return ui::THEME_MODE_LIGHT;
  }
  return i_systemPrefersDark ? ui::THEME_MODE_DARK : ui::THEME_MODE_LIGHT;
}

std::optional<size_t> ShellView::draw(
    const IntegratedState& i_state, const ui::Look& i_look,
    const mvu::Dispatch<IntegratedMsg>& i_dispatch, const Pages& i_pages,
    const std::span<const RailButton> i_buttons) {
  pageKeys(i_state, i_dispatch);
  beginFullWindow();
  const std::optional<size_t> pressed =
      Rail::draw(i_state.page, i_buttons, i_look, i_dispatch);
  ImGui::SameLine(0.0F, 0.0F);
  ImGui::BeginChild("shell", ImVec2(0.0F, 0.0F), ImGuiChildFlags_None,
                    PAGE_FLAGS);
  DeviceBar::draw(i_state, i_look, i_dispatch);
  // Each page has its own child, so that what it keeps, such as the place of
  // a scroll, is its own.
  const bool logcat = i_state.page == PAGE_LOGCAT;
  ImGui::BeginChild(logcat ? "page-logcat" : "page-integrated",
                    ImVec2(0.0F, 0.0F), ImGuiChildFlags_None, PAGE_FLAGS);
  const std::function<void()>& page =
      logcat ? i_pages.logcat : i_pages.integrated;
  if (page) {
    page();
  }
  ImGui::EndChild();
  ImGui::EndChild();
  endFullWindow();

  ChangeDeviceDialog::draw(i_state, i_look, i_dispatch);
  return pressed;
}

}  // namespace iv::integrated
