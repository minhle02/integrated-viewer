#include "iv/integrated/ui/IntegratedView.h"

#include <imgui.h>

#include <algorithm>
#include <cstdint>

#include "iv/integrated/ui/ChangeDeviceDialog.h"
#include "iv/integrated/ui/DeviceBar.h"
#include "iv/ui/Theme.h"

namespace iv::integrated {
namespace {

// The splitters are as thick as the kit makes them.
constexpr float SPLITTER = 4.0F;
// Each widget has a smallest size.
constexpr float SMALLEST_TOP = 160.0F;
constexpr float SMALLEST_BOTTOM = 120.0F;
constexpr float SMALLEST_TERMINAL = 280.0F;
constexpr float SMALLEST_LOGCAT = 320.0F;

constexpr ImGuiWindowFlags WIDGET_FLAGS =
    static_cast<ImGuiWindowFlags>(ImGuiWindowFlags_NoScrollbar) |
    static_cast<ImGuiWindowFlags>(ImGuiWindowFlags_NoScrollWithMouse);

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
  // The widgets meet without gaps.
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0F, 0.0F));
}

void endFullWindow() {
  ImGui::PopStyleVar();
  ImGui::End();
}

// A child area of the window, in which a widget draws.
void widget(const char* const i_id, const ImVec2 i_size,
            const std::function<void()>& i_draw) {
  ImGui::BeginChild(i_id, i_size, ImGuiChildFlags_None, WIDGET_FLAGS);
  if (i_draw) {
    i_draw();
  }
  ImGui::EndChild();
}

}  // namespace

void IntegratedView::draw(const IntegratedState& i_state,
                          const ui::Look& i_look,
                          IntegratedViewMemory& o_memory,
                          const mvu::Dispatch<IntegratedMsg>& i_dispatch,
                          const Widgets& i_widgets) {
  beginFullWindow();
  DeviceBar::draw(i_state, i_look, i_dispatch);

  // The upper half, a splitter, and the lower half.
  const float body = std::max(1.0F, ImGui::GetContentRegionAvail().y);
  const float highestTop =
      std::max(SMALLEST_TOP, body - SPLITTER - SMALLEST_BOTTOM);
  const float top =
      std::clamp(o_memory.topHeight * body, SMALLEST_TOP, highestTop);
  widget("scrcpy", ImVec2(0.0F, top), i_widgets.scrcpy);
  if (const auto size = ui::Splitter::draw({.id = "top-edge",
                                            .kind = ui::SPLITTER_KIND_STACKED,
                                            .size = top,
                                            .smallest = SMALLEST_TOP,
                                            .largest = highestTop},
                                           i_look, o_memory.topSplitter)) {
    o_memory.topHeight = *size / body;
  }

  // The terminal and the log, side by side.
  const float width = std::max(1.0F, ImGui::GetContentRegionAvail().x);
  const float highestTerminal =
      std::max(SMALLEST_TERMINAL, width - SPLITTER - SMALLEST_LOGCAT);
  const float terminal = std::clamp(o_memory.terminalWidth * width,
                                    SMALLEST_TERMINAL, highestTerminal);
  widget("terminal", ImVec2(terminal, 0.0F), i_widgets.terminal);
  ImGui::SameLine(0.0F, 0.0F);
  if (const auto size = ui::Splitter::draw({.id = "side-edge",
                                            .size = terminal,
                                            .smallest = SMALLEST_TERMINAL,
                                            .largest = highestTerminal},
                                           i_look, o_memory.sideSplitter)) {
    o_memory.terminalWidth = *size / width;
  }
  ImGui::SameLine(0.0F, 0.0F);
  widget("logcat", ImVec2(0.0F, 0.0F), i_widgets.logcat);
  endFullWindow();

  ChangeDeviceDialog::draw(i_state, i_look, i_dispatch);
}

}  // namespace iv::integrated
