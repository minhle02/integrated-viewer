#include "iv/logcat/ui/StatusLine.h"

#include <imgui.h>

#include <algorithm>
#include <format>
#include <string>
#include <variant>

#include "iv/logcat/app/stream/StreamUpdate.h"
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

// The text and bar of a load that is i_done through, from 0 to 1.
void loading(const double i_done, const ui::Look& i_look) {
  ui::StatusBar::text(
      std::format("Loading, {}%", static_cast<uint32_t>(i_done * 100.0)),
      i_look);
  ImGui::SameLine(0.0F, ui::SPACING_8);
  ui::Progress::draw(
      {.done = i_done, .width = 120.0F, .height = ui::FONT_SIZE_HEADER},
      i_look);
  ImGui::SameLine(0.0F, ui::SPACING_16);
}

// How much of the lines the log has to check, from 0 to 1.
double checked(const LogBuilding& i_building) {
  if (i_building.linesToCheck == 0U) {
    return 0.0;
  }
  return std::clamp(static_cast<double>(i_building.linesChecked) /
                        static_cast<double>(i_building.linesToCheck),
                    0.0, 1.0);
}

// The same bar as a load of files, for the log being built again after new
// filters. A load of files has its own.
void building(const AppState& i_state, const ui::Look& i_look) {
  if (i_state.log.building &&
      !std::holds_alternative<FilesLoading>(i_state.files.phase)) {
    loading(checked(*i_state.log.building), i_look);
  }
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
  loading(i_files.progress ? loaded(*i_files.progress) : 0.0, i_look);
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

// How the last save went, if there was one.
void saved(const SaveState& i_save, const ui::Look& i_look) {
  if (std::holds_alternative<SaveWriting>(i_save.phase)) {
    item("Saving\u2026", i_look);
  } else if (const auto* const done = std::get_if<SaveSaved>(&i_save.phase)) {
    // A host that makes the download itself does not say how big it is.
    item(done->bytes == 0U
             ? std::format("Saved to {}", Format::fileName(done->destination))
             : std::format("Saved {} to {}", Format::size(done->bytes),
                           Format::fileName(done->destination)),
         i_look);
  } else if (const auto* const failed =
                 std::get_if<SaveFailed>(&i_save.phase)) {
    item(std::format("Not saved: {}", failed->error.message), i_look, true);
  }
}

// What the stream is doing, in a word or two and a color.
void streamPhase(const AppState& i_state, const ui::Look& i_look) {
  const StreamState& stream = i_state.stream;
  if (std::holds_alternative<StreamStarting>(stream.phase)) {
    item(std::format("Opening the log of {}\u2026", stream.serial), i_look);
    return;
  }
  if (const auto* const stopped = std::get_if<StreamStopped>(&stream.phase)) {
    if (stopped->error) {
      item(std::format("Stream stopped: {}", stopped->error->message), i_look,
           true);
    } else {
      item("Stream stopped", i_look);
    }
    return;
  }
  if (i_state.log.rows.scroll.following) {
    ui::StatusBar::dot(ui::MARK_COLOR_GREEN, i_look);
    item(std::format("Streaming from {}", stream.serial), i_look);
  } else {
    ui::StatusBar::dot(ui::MARK_COLOR_YELLOW, i_look);
    ui::StatusBar::marked("View paused, still capturing", ui::MARK_COLOR_YELLOW,
                          i_look);
    ImGui::SameLine(0.0F, ui::SPACING_16);
  }
}

void streamed(const AppState& i_state, const ui::Look& i_look) {
  const StreamState& stream = i_state.stream;
  streamPhase(i_state, i_look);
  if (stream.readError) {
    item(std::format("Cannot read the capture: {}", stream.readError->message),
         i_look, true);
  }
  if (std::holds_alternative<StreamStarting>(stream.phase)) {
    return;
  }
  item(std::format("{} lines", Format::count(stream.lineCount)), i_look);
  item(std::format("{} shown", Format::count(i_state.log.rows.rowCount)),
       i_look);
  building(i_state, i_look);
  if (std::holds_alternative<RowsSeeking>(i_state.log.rows.phase)) {
    item("Finding your line\u2026", i_look);
  }
  if (StreamUpdate::isActive(stream) && i_state.log.rows.scroll.following) {
    item("Following the newest line", i_look);
  }
}

// With nothing open: that, and what there is to stream from.
void nothingOpen(const StreamState& i_stream, const bool i_offersDevices,
                 const ui::Look& i_look) {
  if (i_offersDevices && i_stream.devicesError) {
    item(std::format("Cannot reach the devices: {}",
                     i_stream.devicesError->message),
         i_look, true);
    return;
  }
  item("No files open", i_look);
  const auto ready = std::ranges::count(
      i_stream.devices, ports::DEVICE_STATUS_READY, &ports::Device::status);
  if (i_offersDevices && ready > 0) {
    item(std::format("{} {} ready", ready, ready == 1 ? "device" : "devices"),
         i_look);
  }
}

}  // namespace

void StatusLine::draw(const AppState& i_state, const bool i_offersDevices,
                      const ui::Look& i_look) {
  ui::StatusBar::begin("status", i_look);
  const FilesState& files = i_state.files;
  if (StreamUpdate::isShown(i_state.stream)) {
    streamed(i_state, i_look);
  } else if (files.open.empty()) {
    nothingOpen(i_state.stream, i_offersDevices, i_look);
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
    building(i_state, i_look);
    if (std::holds_alternative<RowsSeeking>(i_state.log.rows.phase)) {
      item("Finding your line\u2026", i_look);
    }
    if (i_state.log.rows.scroll.following) {
      item("Following the newest line", i_look);
    }
  }
  saved(i_state.save, i_look);
  const std::string copied = copyNote(i_state.copy);
  if (!copied.empty()) {
    item(copied, i_look);
  }
  ui::StatusBar::end();
}

}  // namespace iv::logcat
