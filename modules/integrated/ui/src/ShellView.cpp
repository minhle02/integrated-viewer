#include "iv/integrated/ui/ShellView.h"

#include <imgui.h>

#include <cstddef>
#include <functional>
#include <optional>
#include <span>

#include "iv/integrated/ui/Rail.h"
#include "iv/ui/FullWindow.h"

namespace iv::integrated {
namespace {

constexpr ImGuiWindowFlags PAGE_FLAGS = static_cast<ImGuiWindowFlags>(
    static_cast<uint32_t>(ImGuiWindowFlags_NoScrollbar) |
    static_cast<uint32_t>(ImGuiWindowFlags_NoScrollWithMouse));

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
  ui::FullWindow::begin("integrated");
  // The parts meet without gaps.
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0F, 0.0F));
}

void endFullWindow() {
  ImGui::PopStyleVar();
  ui::FullWindow::end();
}

}  // namespace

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
  if (i_pages.bar) {
    i_pages.bar(i_state.page);
  }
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
  return pressed;
}

}  // namespace iv::integrated
