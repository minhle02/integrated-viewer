#include "iv/devicebar/ui/ChangeDeviceDialog.h"

#include <imgui.h>

#include <format>
#include <string>
#include <string_view>

#include "iv/ui/Button.h"
#include "iv/ui/Dialog.h"
#include "iv/ui/Text.h"

namespace iv::devicebar {
namespace {

constexpr float DIALOG_WIDTH = 440.0F;
constexpr float BUTTON_WIDTH = 72.0F;

}  // namespace

void ChangeDeviceDialog::draw(const DeviceBarState& i_state,
                              const std::string_view i_question,
                              const ui::Look& i_look,
                              const mvu::Dispatch<DeviceBarMsg>& i_dispatch) {
  const ui::DialogResult dialog =
      ui::Dialog::begin({.id = "change-device",
                         .title = "Change the device?",
                         .open = i_state.pending.has_value(),
                         .width = DIALOG_WIDTH},
                        i_look);
  if (!dialog.visible) {
    return;
  }
  ui::Text::draw({.text = i_question, .wrap = true}, i_look);
  if (i_state.chosen && i_state.pending) {
    const std::string change =
        std::format("From {} to {}.", *i_state.chosen, *i_state.pending);
    ui::Text::draw(
        {.text = change, .kind = ui::TEXT_KIND_DIM, .monospace = true}, i_look);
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
    i_dispatch.send(ChangeConfirmed{});
  } else if (no || outside || dialog.dismissed) {
    i_dispatch.send(ChangeCancelled{});
  }
}

}  // namespace iv::devicebar
