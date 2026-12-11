#include "iv/logcat/ui/FilesPanel.h"

#include <imgui.h>

#include <algorithm>
#include <format>
#include <string>
#include <variant>

#include "iv/logcat/ui/Format.h"
#include "iv/ui/Button.h"
#include "iv/ui/Dialog.h"
#include "iv/ui/Icons.h"
#include "iv/ui/ListRow.h"
#include "iv/ui/SidePanel.h"
#include "iv/ui/Text.h"

namespace iv::logcat {
namespace {

// Files shown before the list scrolls.
constexpr size_t SHOWN = 8U;
constexpr float DIALOG_WIDTH = 460.0F;

}  // namespace

float FilesPanel::height(const FilesState& i_state) {
  const auto rows =
      static_cast<float>(std::clamp<size_t>(i_state.open.size(), 1U, SHOWN));
  return ui::CONTROL_HEIGHT + ui::SPACING_8 + rows * ui::CONTROL_HEIGHT;
}

void FilesPanel::draw(const FilesState& i_state, const ui::Look& i_look,
                      const mvu::Dispatch<FilesMsg>& i_dispatch) {
  ui::SidePanel::header("Files, oldest first", i_look, [&] {
    if (i_state.open.empty()) {
      return;
    }
    if (ui::Button::draw({.id = "order", .label = "Reorder"}, i_look)) {
      i_dispatch.send(FilesArrangePressed{});
    }
    ImGui::SameLine(0.0F, ui::SPACING_8);
    if (ui::Button::draw(
            {.id = "close", .icon = ui::ICON_X, .tooltip = "Close all files"},
            i_look)) {
      i_dispatch.send(FilesClosePressed{});
    }
  });
  if (i_state.open.empty()) {
    ui::Text::draw({.text = "Nothing open.",
                    .kind = ui::TEXT_KIND_DIM,
                    .margin = ui::SPACING_8},
                   i_look);
    return;
  }
  const bool loading = std::holds_alternative<FilesLoading>(i_state.phase);
  for (size_t index = 0U; index < i_state.open.size(); ++index) {
    const std::string id = std::format("file{}", index);
    const std::string name = Format::fileName(i_state.open[index].path);
    const bool failed = std::ranges::contains(
        i_state.problems, static_cast<uint32_t>(index), &FileProblem::file);
    const bool now =
        loading && i_state.progress && i_state.progress->fileIndex == index;
    const char* note = now ? "loading" : "";
    ui::ListRow::draw({.id = id.c_str(),
                       .label = name,
                       .note = failed ? "could not be read" : note,
                       .noteWrong = failed},
                      i_look);
  }
}

void FilesPanel::drawOrdering(const FilesState& i_state, const ui::Look& i_look,
                              const mvu::Dispatch<FilesMsg>& i_dispatch) {
  const ui::DialogResult dialog =
      ui::Dialog::begin({.id = "order",
                         .title = "Open files",
                         .open = i_state.ordering.has_value(),
                         .width = DIALOG_WIDTH},
                        i_look);
  if (!dialog.visible) {
    return;
  }
  // The dialog is visible only while files are being put in order.
  if (!i_state.ordering) {
    ui::Dialog::end();
    return;
  }
  ui::Text::draw(
      {.text = "Oldest first. Sorted by name: move any that are out of time "
               "order.",
       .kind = ui::TEXT_KIND_DIM,
       .wrap = true},
      i_look);
  const auto& paths = *i_state.ordering;
  const auto rows =
      static_cast<float>(std::clamp<size_t>(paths.size(), 1U, SHOWN));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0F, 0.0F));
  ImGui::BeginChild("chosen", ImVec2(0.0F, rows * ui::CONTROL_HEIGHT));
  for (size_t index = 0U; index < paths.size(); ++index) {
    const std::string id = std::format("chosen{}", index);
    const std::string name = Format::fileName(paths[index].path);
    const ui::ListRowResult row = ui::ListRow::draw(
        {.id = id.c_str(), .label = name, .removable = true, .movable = true},
        i_look);
    if (row.movedUp) {
      i_dispatch.send(FilesMoved{index, FILE_STEP_UP});
    }
    if (row.movedDown) {
      i_dispatch.send(FilesMoved{index, FILE_STEP_DOWN});
    }
    if (row.removed) {
      i_dispatch.send(FilesRemoved{index});
    }
  }
  ImGui::EndChild();
  ImGui::PopStyleVar();
  ImGui::Dummy(ImVec2(0.0F, ui::SPACING_4));

  const bool cancel =
      ui::Button::draw({.id = "cancel", .label = "Cancel"}, i_look);
  ImGui::SameLine(0.0F, ui::SPACING_8);
  const bool open = ui::Button::draw(
      {.id = "open", .label = "Open", .kind = ui::BUTTON_KIND_PRIMARY}, i_look);
  if (open || dialog.accepted) {
    i_dispatch.send(FilesOpenPressed{});
  } else if (cancel || dialog.dismissed) {
    i_dispatch.send(FilesCancelPressed{});
  }
  ui::Dialog::end();
}

}  // namespace iv::logcat
