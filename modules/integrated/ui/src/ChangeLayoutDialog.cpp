#include "iv/integrated/ui/ChangeLayoutDialog.h"

#include <imgui.h>

#include <format>
#include <string>
#include <string_view>

#include "iv/ui/Button.h"
#include "iv/ui/Dialog.h"
#include "iv/ui/Text.h"

namespace iv::integrated {
namespace {

constexpr float DIALOG_WIDTH = 440.0F;
constexpr float BUTTON_WIDTH = 72.0F;

}  // namespace

void ChangeLayoutDialog::draw(const IntegratedState& i_state,
                              const std::string_view i_question,
                              const ui::Look& i_look,
                              const mvu::Dispatch<IntegratedMsg>& i_dispatch) {
  const ui::DialogResult dialog =
      ui::Dialog::begin({.id = "change-layout",
                         .title = "Change the layout?",
                         .open = i_state.pending.has_value(),
                         .width = DIALOG_WIDTH},
                        i_look);
  if (!dialog.visible) {
    return;
  }
  ui::Text::draw({.text = i_question, .wrap = true}, i_look);
  const Layout pending = i_state.pending.value_or(i_state.layout);
  if (i_state.layout < LAYOUT_MAX && pending < LAYOUT_MAX) {
    const std::string change =
        std::format("From {} to {}.", LAYOUTS.at(i_state.layout).name,
                    LAYOUTS.at(pending).name);
    ui::Text::draw({.text = change, .kind = ui::TEXT_KIND_DIM, .wrap = true},
                   i_look);
  }
  // A press of the mouse outside the dialog is as No.
  const bool outside =
      ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
      !ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows);
  const float right = ImGui::GetContentRegionAvail().x;
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + right - BUTTON_WIDTH * 2.0F -
                       ui::SPACING_8);
  const bool no = ui::Button::draw(
      {.id = "no", .label = "No", .width = BUTTON_WIDTH}, i_look);
  ImGui::SameLine(0.0F, ui::SPACING_8);
  const bool yes = ui::Button::draw({.id = "yes",
                                     .label = "Yes",
                                     .kind = ui::BUTTON_KIND_PRIMARY,
                                     .width = BUTTON_WIDTH},
                                    i_look);
  ui::Dialog::end();
  if (yes) {
    i_dispatch.send(LayoutConfirmed{});
  } else if (no || outside || dialog.dismissed) {
    i_dispatch.send(LayoutCancelled{});
  }
}

}  // namespace iv::integrated
