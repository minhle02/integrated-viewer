#include "iv/logcat/ui/StatusLine.h"

#include <imgui.h>

#include <algorithm>
#include <format>
#include <string>
#include <variant>

#include "iv/logcat/ui/Format.h"
#include "iv/ui/Progress.h"
#include "iv/ui/StatusBar.h"

namespace iv::logcat {
namespace {

void item(const std::string& i_text, const ui::Look& i_look,
          const bool i_wrong = false) {
  ui::StatusBar::text(i_text, i_look, i_wrong);
  ImGui::SameLine(0.0F, ui::SPACING_16);
}

// How much of all the files is loaded, from 0 to 1.
double loaded(const LoadProgress& i_progress) {
  const double file = i_progress.fileSize == 0U
                          ? 0.0
                          : static_cast<double>(i_progress.fileBytesDone) /
                                static_cast<double>(i_progress.fileSize);
  return std::clamp((static_cast<double>(i_progress.fileIndex) + file) /
                        std::max<uint32_t>(1U, i_progress.fileCount),
                    0.0, 1.0);
}

void load(const FilesState& i_files, const ui::Look& i_look) {
  if (const auto* const failed = std::get_if<FilesFailed>(&i_files.phase)) {
    item(std::format("Loading stopped: {}", failed->error.message), i_look,
         true);
  }
  if (!i_files.problems.empty()) {
    item(std::format("{} could not be read: {}",
                     Format::count(i_files.problems.size()),
                     i_files.problems.front().error.message),
         i_look, true);
  }
  if (!std::holds_alternative<FilesLoading>(i_files.phase)) {
    return;
  }
  const double done = i_files.progress ? loaded(*i_files.progress) : 0.0;
  ui::StatusBar::text(
      std::format("Loading, {}%", static_cast<uint32_t>(done * 100.0)), i_look);
  ImGui::SameLine(0.0F, ui::SPACING_8);
  ui::Progress::draw(
      {.done = done, .width = 120.0F, .height = ui::FONT_SIZE_HEADER}, i_look);
  ImGui::SameLine(0.0F, ui::SPACING_16);
}

std::string copyNote(const CopyState& i_copy) {
  if (std::holds_alternative<CopyCollecting>(i_copy.phase)) {
    return "Copying\u2026";
  }
  if (std::holds_alternative<CopyIncomplete>(i_copy.phase)) {
    return "Not copied: some lines could not be read";
  }
  const auto* const done = std::get_if<CopyDone>(&i_copy.phase);
  if (done == nullptr) {
    return {};
  }
  if (done->cut) {
    return std::format("Copied the first {} selected lines",
                       Format::count(done->lineCount));
  }
  return std::format("Copied {} {}", Format::count(done->lineCount),
                     done->lineCount == 1U ? "line" : "lines");
}

}  // namespace

void StatusLine::draw(const AppState& i_state, const ui::Look& i_look) {
  ui::StatusBar::begin("status", i_look);
  const FilesState& files = i_state.files;
  if (files.open.empty()) {
    item("No files open", i_look);
  } else {
    item(std::format("{} {}", Format::count(files.open.size()),
                     files.open.size() == 1U ? "file" : "files"),
         i_look);
    if (files.progress) {
      item(std::format("{} lines", Format::count(files.progress->lineCount)),
           i_look);
    }
    item(std::format("{} shown", Format::count(i_state.log.rows.rowCount)),
         i_look);
    load(files, i_look);
    if (std::holds_alternative<RowsSeeking>(i_state.log.rows.phase)) {
      item("Finding your line\u2026", i_look);
    }
    if (i_state.log.rows.scroll.following) {
      item("Following the newest line", i_look);
    }
  }
  const std::string copied = copyNote(i_state.copy);
  if (!copied.empty()) {
    item(copied, i_look);
  }
  ui::StatusBar::end();
}

}  // namespace iv::logcat
