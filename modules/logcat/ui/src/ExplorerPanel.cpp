#include "iv/logcat/ui/ExplorerPanel.h"

#include <imgui.h>

#include <algorithm>
#include <format>
#include <string>
#include <vector>

#include "iv/base/PathText.h"
#include "iv/logcat/app/explorer/ExplorerRows.h"
#include "iv/logcat/app/save/SaveUpdate.h"
#include "iv/logcat/ui/Format.h"
#include "iv/ui/Button.h"
#include "iv/ui/Dialog.h"
#include "iv/ui/EmptyState.h"
#include "iv/ui/Icons.h"
#include "iv/ui/SidePanel.h"
#include "iv/ui/Text.h"
#include "iv/ui/TreeRow.h"

namespace iv::logcat {
namespace {

constexpr float DIALOG_WIDTH = 420.0F;
constexpr float INDENT = 14.0F;
// Names of captures said in the question before "and n more".
constexpr size_t NAMES_SHOWN = 5U;

constexpr const char* MIXED = "Tick the files of one source alone";

// The width of the delete button, which stands at the right edge.
constexpr float DELETE_WIDTH = 56.0F;

void header(const ExplorerState& i_state, const SaveState& i_save,
            const ui::Look& i_look,
            const mvu::Dispatch<ExplorerMsg>& i_dispatch) {
  const float right = ImGui::GetCursorScreenPos().x +
                      ImGui::GetContentRegionAvail().x - ui::SPACING_8;
  // No title: the tab above says it.
  ui::SidePanel::header("", i_look, [&] {
    const float top = ImGui::GetCursorScreenPos().y;
    if (ExplorerRows::canOpenFolders(i_state)) {
      if (ui::Button::draw({.id = "folder",
                            .icon = ui::ICON_FOLDER_OPEN,
                            .tooltip = "Open a folder"},
                           i_look)) {
        i_dispatch.send(FolderPressed{});
      }
      ImGui::SameLine(0.0F, ui::SPACING_8);
    }
    const size_t ticks = ExplorerRows::tickCount(i_state);
    const ExplorerSource* const source = ExplorerRows::tickedSource(i_state);
    // Ticks in two sources, or in a source and a folder.
    const bool mixed = ticks > 0U && !ExplorerRows::openable(i_state);
    const std::string label =
        ticks == 0U ? "Open" : std::format("Open {}", ticks);
    if (ui::Button::draw({.id = "open",
                          .label = label,
                          .kind = ui::BUTTON_KIND_PRIMARY,
                          .disabled = ticks == 0U || mixed,
                          .tooltip = mixed ? MIXED : "Open the ticked files"},
                         i_look)) {
      i_dispatch.send(OpenPressed{});
    }
    ImGui::SameLine(0.0F, ui::SPACING_8);
    const char* saveWhy = "Save the ticked captures as one file, by name";
    if (mixed) {
      saveWhy = MIXED;
    } else if (source != nullptr) {
      saveWhy = !source->entry.canSave       ? "These logs cannot be saved here"
                : SaveUpdate::isBusy(i_save) ? "Saving\u2026"
                                             : "Save the ticked logs";
    } else if (!SaveUpdate::savesAny(i_save)) {
      saveWhy = "Saving is not available on this page";
    } else if (ticks == 0U) {
      saveWhy = "Tick past streaming data to save it as one file";
    } else if (!ExplorerRows::savable(i_state)) {
      saveWhy = "Only past streaming data can be saved";
    } else if (SaveUpdate::isBusy(i_save)) {
      saveWhy = "Saving\u2026";
    }
    if (ui::Button::draw({.id = "save",
                          .icon = ui::ICON_SAVE,
                          .disabled = !ExplorerRows::savable(i_state) ||
                                      SaveUpdate::isBusy(i_save),
                          .tooltip = saveWhy},
                         i_look)) {
      i_dispatch.send(SaveTickedPressed{});
    }

    // Delete stands apart, at the right edge, as it cannot be undone.
    ImGui::SetCursorScreenPos(ImVec2(right - DELETE_WIDTH, top));
    const bool deletable = ExplorerRows::deletable(i_state);
    const std::string count = ticks == 0U ? "" : std::format("{}", ticks);
    // Ticked files that are not captures are told apart from nothing ticked.
    const char* why = "Delete the ticked captures";
    if (ticks == 0U) {
      why = "Tick captures to delete them";
    } else if (!deletable) {
      why = "Only past streaming data can be deleted";
    }
    if (ui::Button::draw({.id = "delete",
                          .icon = ui::ICON_TRASH_2,
                          .label = count,
                          .disabled = !deletable,
                          .tooltip = why,
                          .width = DELETE_WIDTH},
                         i_look)) {
      i_dispatch.send(DeletePressed{});
    }
  });
}

void problem(const ExplorerState& i_state, const ui::Look& i_look,
             const mvu::Dispatch<ExplorerMsg>& i_dispatch) {
  if (!i_state.problem) {
    return;
  }
  ui::Text::draw({.text = i_state.problem->message,
                  .kind = ui::TEXT_KIND_ERROR,
                  .wrap = true,
                  .margin = ui::SPACING_8},
                 i_look);
  if (ui::Button::draw({.id = "dismiss", .label = "Dismiss"}, i_look)) {
    i_dispatch.send(ExplorerProblemDismissed{});
  }
}

// A row of a source or of one of its files.
void sourceRow(const ExplorerRow& i_row, const uint64_t i_source,
               const char* const i_id, const bool i_saving,
               const ui::Look& i_look,
               const mvu::Dispatch<ExplorerMsg>& i_dispatch) {
  const bool root = i_row.root;
  const std::string name = base::PathText::utf8(i_row.name);
  // While the source saves, it stays.
  const ui::TreeRowResult result = ui::TreeRow::draw(
      {.id = i_id,
       .label = name,
       .kind = root ? ui::TREE_ROW_KIND_FOLDER : ui::TREE_ROW_KIND_FILE,
       .depth = i_row.depth,
       .expanded = i_row.expanded,
       .checked = i_row.ticked,
       .openable = root,
       .closable = root && !i_row.download && !i_saving,
       .deletable = root && i_row.download && !i_saving},
      i_look);
  const SourceFile file{i_source, i_row.index};
  if (result.opened && !root) {
    i_dispatch.send(SourceFileOpened{file});
  }
  if (result.expandToggled || (root && result.clicked)) {
    i_dispatch.send(SourceToggled{i_source});
  } else if (root && result.toggled) {
    i_dispatch.send(SourceTicked{i_source});
  } else if (!root && (result.toggled || result.clicked)) {
    i_dispatch.send(SourceFileTicked{file});
  }
  if (result.openPressed) {
    i_dispatch.send(SourceOpenPressed{i_source});
  }
  if (result.closed || result.deleted) {
    i_dispatch.send(SourceRemovePressed{i_source});
  }
}

void row(const ExplorerRow& i_row, const size_t i_index,
         const SaveState& i_save, const ui::Look& i_look,
         const mvu::Dispatch<ExplorerMsg>& i_dispatch) {
  const std::string id = std::format("node{}", i_index);
  const float indent = static_cast<float>(i_row.depth) * INDENT;
  if (i_row.kind == EXPLORER_ROW_MORE) {
    ui::Text::draw(
        {.text = std::format("{} more, not shown", Format::count(i_row.hidden)),
         .kind = ui::TEXT_KIND_DIM,
         .margin = ui::SPACING_8 + indent + ui::SPACING_16},
        i_look);
    return;
  }
  if (i_row.kind == EXPLORER_ROW_FAILED) {
    ui::Text::draw({.text = i_row.error ? i_row.error->message : std::string(),
                    .kind = ui::TEXT_KIND_ERROR,
                    .margin = ui::SPACING_8 + indent},
                   i_look);
    return;
  }
  if (i_row.source) {
    sourceRow(i_row, *i_row.source, id.c_str(),
              SaveUpdate::isSaving(i_save, *i_row.source), i_look, i_dispatch);
    return;
  }
  const bool folder = i_row.kind == EXPLORER_ROW_FOLDER;
  const std::string name = base::PathText::utf8(i_row.name);
  std::string note =
      folder ? (i_row.loading ? "loading" : "") : Format::size(i_row.size);
  if (i_row.busy) {
    note = "in use";
  }
  const ui::TreeRowResult result = ui::TreeRow::draw(
      {.id = id.c_str(),
       .label = name,
       .kind = folder ? ui::TREE_ROW_KIND_FOLDER : ui::TREE_ROW_KIND_FILE,
       .depth = i_row.depth,
       .expanded = i_row.expanded,
       .checked = i_row.ticked,
       .note = note,
       .disabled = i_row.busy,
       .refreshable = i_row.root,
       .closable = i_row.root && !i_row.permanent,
       .deletable = i_row.deletable},
      i_look);
  const FolderRef folderRef{i_row.volume, i_row.path};
  const ports::FileRef fileRef{i_row.volume, i_row.path};
  if (result.expandToggled || (folder && result.clicked)) {
    i_dispatch.send(FolderToggled{folderRef});
  } else if (result.toggled || (!folder && result.clicked)) {
    if (folder) {
      i_dispatch.send(FolderTicked{folderRef});
    } else {
      i_dispatch.send(FileTicked{fileRef});
    }
  }
  if (result.opened && !folder) {
    i_dispatch.send(FileOpened{fileRef});
  }
  if (result.refreshed) {
    i_dispatch.send(Refreshed{folderRef});
  }
  if (result.closed) {
    i_dispatch.send(RootRemoved{folderRef});
  }
  if (result.deleted) {
    i_dispatch.send(CacheDeletePressed{folderRef});
  }
}

}  // namespace

void ExplorerPanel::draw(const ExplorerState& i_state, const SaveState& i_save,
                         const ui::Look& i_look,
                         const mvu::Dispatch<ExplorerMsg>& i_dispatch) {
  header(i_state, i_save, i_look, i_dispatch);
  problem(i_state, i_look, i_dispatch);
  if (i_state.roots.empty() && i_state.sources.empty()) {
    const bool canOpen = ExplorerRows::canOpenFolders(i_state);
    const bool open = ui::EmptyState::draw(
        {.message =
             canOpen ? "No folder open" : "Folders cannot be browsed here",
         .action = canOpen ? "Open a folder" : ""},
        i_look);
    if (open) {
      i_dispatch.send(FolderPressed{});
    }
    return;
  }
  const std::vector<ExplorerRow> rows = ExplorerRows::of(i_state);
  ImGuiListClipper clipper;
  clipper.Begin(static_cast<int>(rows.size()), ui::CONTROL_HEIGHT);
  while (clipper.Step()) {
    for (int index = clipper.DisplayStart; index < clipper.DisplayEnd;
         ++index) {
      const auto at = static_cast<size_t>(index);
      row(rows[at], at, i_save, i_look, i_dispatch);
    }
  }
}

namespace {

// The question about captures: what is deleted and what it takes.
void captureQuestion(const ExplorerState& i_state, const ui::Look& i_look,
                     const mvu::Dispatch<ExplorerMsg>& i_dispatch) {
  const bool asking =
      i_state.deletingCaptures && !i_state.deletingCaptures->started;
  const ui::DialogResult dialog = ui::Dialog::begin({.id = "delete-captures",
                                                     .title = "Delete captures",
                                                     .open = asking,
                                                     .width = DIALOG_WIDTH},
                                                    i_look);
  if (!dialog.visible) {
    return;
  }
  // Visible only while a deletion is asked about.
  if (!asking) {
    ui::Dialog::end();
    return;
  }
  const CaptureDelete& asked = *i_state.deletingCaptures;
  const size_t total = asked.files.paths.size();
  ui::Text::draw({.text = std::format("Delete {} {} ({})?", total,
                                      total == 1U ? "capture" : "captures",
                                      Format::size(asked.bytes)),
                  .wrap = true},
                 i_look);
  std::string names;
  for (size_t index = 0U; index < std::min(total, NAMES_SHOWN); ++index) {
    names += names.empty() ? "" : ", ";
    names += Format::fileName(asked.files.paths[index]);
  }
  if (total > NAMES_SHOWN) {
    names += std::format(", and {} more", total - NAMES_SHOWN);
  }
  ui::Text::draw({.text = names, .monospace = true, .wrap = true}, i_look);
  if (std::ranges::any_of(asked.files.paths,
                          [&](const std::filesystem::path& i_path) {
                            return i_state.viewed.contains(i_path);
                          })) {
    ui::Text::draw({.text = "The log on screen shows one of these, and is "
                            "closed.",
                    .wrap = true},
                   i_look);
  }
  ui::Text::draw(
      {.text = "Their caches are deleted too. This cannot be undone.",
       .kind = ui::TEXT_KIND_DIM,
       .wrap = true},
      i_look);
  ImGui::Dummy(ImVec2(0.0F, ui::SPACING_4));
  const bool cancel =
      ui::Button::draw({.id = "cancel", .label = "Cancel"}, i_look);
  ImGui::SameLine(0.0F, ui::SPACING_8);
  const bool remove = ui::Button::draw(
      {.id = "delete", .label = "Delete", .kind = ui::BUTTON_KIND_PRIMARY},
      i_look);
  if (remove || dialog.accepted) {
    i_dispatch.send(CapturesDeleteConfirmed{});
  } else if (cancel || dialog.dismissed) {
    i_dispatch.send(CapturesDeleteCancelled{});
  }
  ui::Dialog::end();
}

// The question about a download.
void downloadQuestion(const ExplorerState& i_state, const ui::Look& i_look,
                      const mvu::Dispatch<ExplorerMsg>& i_dispatch) {
  const ExplorerSource* const source =
      i_state.deletingSource
          ? ExplorerRows::sourceOf(i_state, *i_state.deletingSource)
          : nullptr;
  const ui::DialogResult dialog = ui::Dialog::begin({.id = "delete-download",
                                                     .title = "Delete download",
                                                     .open = source != nullptr,
                                                     .width = DIALOG_WIDTH},
                                                    i_look);
  if (!dialog.visible) {
    return;
  }
  if (source == nullptr) {
    ui::Dialog::end();
    return;
  }
  ui::Text::draw(
      {.text = std::format("Delete the downloaded logs of {} ({})?",
                           source->entry.title, source->entry.files.size()),
       .wrap = true},
      i_look);
  ui::Text::draw({.text = "Nothing on the server is deleted.",
                  .kind = ui::TEXT_KIND_DIM,
                  .wrap = true},
                 i_look);
  ImGui::Dummy(ImVec2(0.0F, ui::SPACING_4));
  const bool cancel =
      ui::Button::draw({.id = "cancel", .label = "Cancel"}, i_look);
  ImGui::SameLine(0.0F, ui::SPACING_8);
  const bool remove = ui::Button::draw(
      {.id = "delete", .label = "Delete", .kind = ui::BUTTON_KIND_PRIMARY},
      i_look);
  if (remove || dialog.accepted) {
    i_dispatch.send(SourceDeleteConfirmed{});
  } else if (cancel || dialog.dismissed) {
    i_dispatch.send(SourceDeleteCancelled{});
  }
  ui::Dialog::end();
}

}  // namespace

void ExplorerPanel::drawDialogs(const ExplorerState& i_state,
                                const ui::Look& i_look,
                                const mvu::Dispatch<ExplorerMsg>& i_dispatch) {
  captureQuestion(i_state, i_look, i_dispatch);
  downloadQuestion(i_state, i_look, i_dispatch);
  const bool asking = i_state.deleting && !i_state.deleting->started;
  const ui::DialogResult dialog = ui::Dialog::begin({.id = "delete-caches",
                                                     .title = "Delete caches",
                                                     .open = asking,
                                                     .width = DIALOG_WIDTH},
                                                    i_look);
  if (!dialog.visible) {
    return;
  }
  // Visible only while a deletion is asked about.
  if (!asking) {
    ui::Dialog::end();
    return;
  }
  ui::Text::draw({.text = base::PathText::utf8(i_state.deleting->folder.path),
                  .monospace = true,
                  .wrap = true},
                 i_look);
  ui::Text::draw({.text = "Everything in this folder is deleted. The caches "
                          "are made again when a file is opened.",
                  .kind = ui::TEXT_KIND_DIM,
                  .wrap = true},
                 i_look);
  ImGui::Dummy(ImVec2(0.0F, ui::SPACING_4));
  const bool cancel =
      ui::Button::draw({.id = "cancel", .label = "Cancel"}, i_look);
  ImGui::SameLine(0.0F, ui::SPACING_8);
  const bool remove = ui::Button::draw(
      {.id = "delete", .label = "Delete", .kind = ui::BUTTON_KIND_PRIMARY},
      i_look);
  if (remove) {
    i_dispatch.send(CacheDeleteConfirmed{});
  } else if (cancel || dialog.dismissed) {
    i_dispatch.send(CacheDeleteCancelled{});
  }
  ui::Dialog::end();
}

}  // namespace iv::logcat
