#include "iv/terminal/ui/QuickDialog.h"

#include <imgui.h>

#include <string>
#include <utility>

#include "iv/terminal/core/QuickCommands.h"
#include "iv/ui/Button.h"
#include "iv/ui/ColorPicker.h"
#include "iv/ui/Dialog.h"
#include "iv/ui/Icons.h"
#include "iv/ui/Text.h"
#include "iv/ui/TextField.h"
#include "iv/ui/Tokens.h"

namespace iv::terminal {
namespace {

constexpr float DIALOG_WIDTH = 700.0F;
constexpr float LIST_HEIGHT = 380.0F;
constexpr float REMOVE_WIDTH = 124.0F;
constexpr float COMMAND_HEIGHT = 72.0F;
constexpr float ACTION_WIDTH = 72.0F;

}  // namespace

void QuickDialog::groupRow(const QuickGroup& i_group, const ui::Look& i_look,
                           const mvu::Dispatch<TerminalMsg>& i_dispatch) {
  const auto typed = m_names.find(i_group.id);
  const std::string name =
      typed != m_names.end() ? typed->second : i_group.name;
  const float field = ImGui::GetContentRegionAvail().x -
                      ui::ColorPicker::width(i_look) - REMOVE_WIDTH -
                      2.0F * ui::SPACING_8;
  ImGui::BeginGroup();
  ImGui::PushID("color");
  if (const auto picked = ui::ColorPicker::draw(
          {.id = "colors", .chosen = i_group.color}, i_look)) {
    i_dispatch.send(GroupChanged{i_group.id, name, *picked});
  }
  ImGui::PopID();
  ImGui::EndGroup();
  ImGui::SameLine(0.0F, ui::SPACING_8);
  const auto result = ui::TextField::draw(
      {.id = "name", .value = name, .width = field}, i_look);
  if (result.changed) {
    m_names[i_group.id] = *result.changed;
  }
  if (result.left) {
    if (const auto now = m_names.find(i_group.id); now != m_names.end()) {
      if (!QuickCommands::trimmed(now->second).empty() &&
          now->second != i_group.name) {
        i_dispatch.send(GroupChanged{i_group.id, now->second, i_group.color});
      }
      m_names.erase(now);
    }
  }
  ImGui::SameLine(0.0F, ui::SPACING_8);
  if (ui::Button::draw({.id = "remove",
                        .icon = ui::ICON_TRASH_2,
                        .label = "Remove group",
                        .width = REMOVE_WIDTH},
                       i_look)) {
    i_dispatch.send(GroupRemoved{i_group.id});
  }
}

void QuickDialog::commandEditor(const QuickGroup& i_group,
                                const ui::Look& i_look,
                                const mvu::Dispatch<TerminalMsg>& i_dispatch) {
  CommandDraft& draft = m_drafts[i_group.id];
  // The commands as chips: the name picks it for a change, the X removes it.
  for (const QuickCommand& command : i_group.commands) {
    ImGui::PushID(static_cast<int>(command.id));
    if (ui::Button::draw({.id = "pick", .label = command.label}, i_look)) {
      draft = {command.id, command.label, command.command};
    }
    ImGui::SameLine(0.0F, 0.0F);
    if (ui::Button::draw({.id = "x", .icon = ui::ICON_X, .tooltip = "Remove"},
                         i_look)) {
      i_dispatch.send(CommandRemoved{i_group.id, command.id});
      if (draft.command == command.id) {
        draft = {};
      }
    }
    ImGui::PopID();
    ImGui::SameLine(0.0F, ui::SPACING_8);
  }
  ImGui::NewLine();

  const auto label = ui::TextField::draw(
      {.id = "label", .value = draft.label, .hint = "Label"}, i_look);
  if (label.changed) {
    draft.label = *label.changed;
  }
  const auto text =
      ui::TextField::draw({.id = "command",
                           .value = draft.text,
                           .hint = "Command, one line for each Enter",
                           .monospace = true,
                           .height = COMMAND_HEIGHT},
                          i_look);
  if (text.changed) {
    draft.text = *text.changed;
  }
  const bool ready = !QuickCommands::trimmed(draft.label).empty() &&
                     !QuickCommands::trimmed(draft.text).empty();
  const bool changing = draft.command != 0U;
  if (ui::Button::draw({.id = "save",
                        .icon = changing ? ui::ICON_CHECK : ui::ICON_PLUS,
                        .label = changing ? "Save" : "Add",
                        .kind = ui::BUTTON_KIND_PRIMARY,
                        .disabled = !ready,
                        .width = ACTION_WIDTH},
                       i_look)) {
    if (changing) {
      i_dispatch.send(
          CommandChanged{i_group.id, draft.command, draft.label, draft.text});
    } else {
      i_dispatch.send(CommandAdded{i_group.id, draft.label, draft.text});
    }
    draft = {};
  }
  if (changing) {
    ImGui::SameLine(0.0F, ui::SPACING_8);
    if (ui::Button::draw({.id = "cancel", .label = "New"}, i_look)) {
      draft = {};
    }
  }
}

std::optional<QuickTransfer> QuickDialog::draw(
    const TerminalState& i_state, const ui::Look& i_look,
    const mvu::Dispatch<TerminalMsg>& i_dispatch) {
  const auto dialog = ui::Dialog::begin({.id = "quick-dialog",
                                         .title = "Manage quick commands",
                                         .open = m_open,
                                         .width = DIALOG_WIDTH},
                                        i_look);
  if (!dialog.visible) {
    return std::nullopt;
  }
  if (!m_newColorSet) {
    m_newColor = QuickCommands::nextFreeColor(i_state.groups);
    m_newColorSet = true;
  }

  // A new group.
  ImGui::PushID("new");
  if (const auto picked = ui::ColorPicker::draw(
          {.id = "colors", .chosen = m_newColor}, i_look)) {
    m_newColor = *picked;
  }
  ImGui::SameLine(0.0F, ui::SPACING_8);
  const float field =
      ImGui::GetContentRegionAvail().x - REMOVE_WIDTH - ui::SPACING_8;
  const auto name = ui::TextField::draw({.id = "name",
                                         .value = m_newName,
                                         .hint = "Name of a new group",
                                         .width = field},
                                        i_look);
  if (name.changed) {
    m_newName = *name.changed;
  }
  ImGui::SameLine(0.0F, ui::SPACING_8);
  if (ui::Button::draw({.id = "add",
                        .icon = ui::ICON_PLUS,
                        .label = "Add group",
                        .kind = ui::BUTTON_KIND_PRIMARY,
                        .disabled = QuickCommands::trimmed(m_newName).empty(),
                        .width = REMOVE_WIDTH},
                       i_look)) {
    i_dispatch.send(GroupAdded{m_newName, m_newColor});
    m_newName.clear();
    m_newColorSet = false;
  }
  ImGui::PopID();

  ImGui::BeginChild("groups", ImVec2(0.0F, LIST_HEIGHT));
  for (const QuickGroup& group : i_state.groups) {
    ImGui::PushID(static_cast<int>(group.id));
    ImGui::Separator();
    groupRow(group, i_look, i_dispatch);
    commandEditor(group, i_look, i_dispatch);
    ImGui::PopID();
  }
  if (i_state.groups.empty()) {
    ui::Text::draw({.text = "No groups yet.", .kind = ui::TEXT_KIND_DIM},
                   i_look);
  }
  ImGui::EndChild();

  std::optional<QuickTransfer> transfer;
  if (ui::Button::draw(
          {.id = "import", .label = "Import…", .width = ACTION_WIDTH},
          i_look)) {
    transfer = QUICK_TRANSFER_IMPORT;
  }
  ImGui::SameLine(0.0F, ui::SPACING_8);
  if (ui::Button::draw({.id = "export",
                        .label = "Export…",
                        .disabled = i_state.groups.empty(),
                        .width = ACTION_WIDTH},
                       i_look)) {
    transfer = QUICK_TRANSFER_EXPORT;
  }
  ImGui::SameLine();
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() +
                       ImGui::GetContentRegionAvail().x - ACTION_WIDTH);
  if (ui::Button::draw({.id = "done", .label = "Done", .width = ACTION_WIDTH},
                       i_look) ||
      dialog.dismissed || transfer) {
    m_open = false;
  }
  ui::Dialog::end();
  return transfer;
}

}  // namespace iv::terminal
