#include "iv/terminal/ui/TerminalWidgetView.h"

#include <imgui.h>

#include <algorithm>
#include <string_view>
#include <variant>

#include "TerminalParts.h"
#include "iv/ui/Text.h"
#include "iv/ui/Toolbar.h"

namespace iv::terminal {
namespace {

// The user of the shell that runs, once known.
std::string_view userOf(const TerminalState& i_state) {
  if (!i_state.isRoot || !std::holds_alternative<ShellRunning>(i_state.phase)) {
    return {};
  }
  return *i_state.isRoot ? "as root" : "as shell";
}

void toolbar(const TerminalState& i_state, const ui::Look& i_look,
             const mvu::Dispatch<TerminalMsg>& i_dispatch) {
  ui::Toolbar::begin("terminal-bar", i_look);
  ui::Text::draw({.text = "Terminal", .kind = ui::TEXT_KIND_DIM}, i_look);
  ImGui::SameLine(0.0F, ui::SPACING_12);
  TerminalParts::actionButton(i_state, i_look, i_dispatch);
  ui::Toolbar::divider(i_look);
  TerminalParts::rootButtons(i_state, i_look, i_dispatch);
  // The user of the shell, at the right end.
  if (const std::string_view user = userOf(i_state); !user.empty()) {
    const float width = ui::Text::width({.text = user}, i_look);
    ImGui::SameLine();
    ImGui::SetCursorPosX(
        std::max(ImGui::GetCursorPosX(),
                 ImGui::GetWindowWidth() - width - ui::SPACING_12));
    ui::Text::draw({.text = user, .kind = ui::TEXT_KIND_DIM}, i_look);
  }
  ui::Toolbar::end();
}

}  // namespace

TerminalWidgetView::TerminalWidgetView(ScreenView& o_screen)
    : m_screen(o_screen) {}

void TerminalWidgetView::draw(const TerminalState& i_state,
                              const ui::Look& i_look,
                              const mvu::Dispatch<TerminalMsg>& i_dispatch) {
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0F, 0.0F));
  toolbar(i_state, i_look, i_dispatch);

  const float quick = TerminalParts::quickHeight(
      i_state, ImGui::GetContentRegionAvail().x, i_look);
  const float body = std::max(1.0F, ImGui::GetContentRegionAvail().y - quick);
  TerminalParts::screenArea(i_state, m_screen,
                            "Choose a device in the bar above.", body, i_look,
                            i_dispatch);
  TerminalParts::quickBar(i_state, m_dialog, i_look, i_dispatch);
  ImGui::PopStyleVar();
  m_dialog.draw(i_state, i_look, i_dispatch);
}

}  // namespace iv::terminal
