#include "iv/logcat/ui/StatusLine.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

#include "iv/logcat/app/LoadBar.h"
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

// The text and bar of work that is i_done through, from 0 to 1.
void barred(const std::string_view i_work, const double i_done,
            const ui::Look& i_look) {
  ui::StatusBar::text(
      std::format("{}, {}%", i_work, static_cast<uint32_t>(i_done * 100.0)),
      i_look);
  ImGui::SameLine(0.0F, ui::SPACING_8);
  ui::Progress::draw(
      {.done = i_done, .width = 120.0F, .height = ui::FONT_SIZE_HEADER},
      i_look);
  ImGui::SameLine(0.0F, ui::SPACING_16);
}

// The one bar, of a load of files or of the log built again after new filters.
void progress(const AppState& i_state, const ui::Look& i_look) {
  if (const std::optional<double> done = LoadBar::done(i_state)) {
    barred("Loading", *done, i_look);
  }
}

// What went wrong with a load of files.
void problems(const FilesState& i_files, const ui::Look& i_look) {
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
}

// What a copy of a field gives, one and several, by CopyField.
struct Noun {
  std::string_view one;
  std::string_view several;
};
constexpr std::array<Noun, COPY_FIELD_MAX> NOUNS = {{
    {"line", "lines"},
    {"file name", "file names"},
    {"time", "times"},
    {"PID", "PIDs"},
    {"TID", "TIDs"},
    {"level", "levels"},
    {"tag", "tags"},
    {"message", "messages"},
}};

// What a copy of a field, not of whole lines, says it did.
std::string fieldNote(const CopyDone& i_done) {
  const Noun& noun = NOUNS.at(i_done.as.field);
  const uint64_t values = i_done.valueCount;
  const std::string_view word = values == 1U ? noun.one : noun.several;
  if (i_done.as.filter && values == 0U) {
    return std::format("Not copied: no line has a {}", noun.one);
  }
  if (i_done.as.filter) {
    return i_done.cut ? std::format(
                            "Copied a filter of {} {}, from the first "
                            "{} selected lines",
                            Format::count(values), word,
                            Format::count(i_done.lineCount))
                      : std::format("Copied a filter of {} {}",
                                    Format::count(values), word);
  }
  return i_done.cut
             ? std::format("Copied the {} of the first {} selected lines",
                           noun.several, Format::count(i_done.lineCount))
             : std::format("Copied {} {}", Format::count(values), word);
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
  if (done->as.field != COPY_FIELD_LINE) {
    return fieldNote(*done);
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
  if (const auto* const writing = std::get_if<SaveWriting>(&i_save.phase)) {
    if (writing->done) {
      barred("Saving", *writing->done, i_look);
    } else {
      item("Saving\u2026", i_look);
    }
  } else if (const auto* const done = std::get_if<SaveSaved>(&i_save.phase)) {
    // A host that makes the download itself does not say how big it is.
    item(done->destination.empty() ? std::string("Saved")
         : done->bytes == 0U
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
  if (stream.joinState == JOIN_STATE_JOINING) {
    item("Joining the log of the other window\u2026", i_look);
  } else if (stream.joinState == JOIN_STATE_GAP) {
    item("Some lines may be missing where the two logs join.", i_look, true);
  }
  if (std::holds_alternative<StreamStarting>(stream.phase)) {
    return;
  }
  item(std::format("{} lines", Format::count(stream.lineCount)), i_look);
  item(std::format("{} shown", Format::count(i_state.log.rows.rowCount)),
       i_look);
  progress(i_state, i_look);
  if (std::holds_alternative<RowsSeeking>(i_state.log.rows.phase)) {
    item("Finding your line\u2026", i_look);
  }
  if (StreamUpdate::isActive(stream) && i_state.log.rows.scroll.following) {
    item("Following the newest line", i_look);
  }
}

// With nothing open: that, and what there is to stream from.
void nothingOpen(const StreamState& i_stream, const StatusLineOffers& i_offers,
                 const ui::Look& i_look) {
  if (i_offers.devices && i_stream.devicesError) {
    item(std::format("Cannot reach the devices: {}",
                     i_stream.devicesError->message),
         i_look, true);
    return;
  }
  item(i_offers.files ? "No files open" : "Not streaming", i_look);
  const auto ready = std::ranges::count(
      i_stream.devices, ports::DEVICE_STATUS_READY, &ports::Device::status);
  if (i_offers.devices && ready > 0) {
    item(std::format("{} {} ready", ready, ready == 1 ? "device" : "devices"),
         i_look);
  }
}

}  // namespace

void StatusLine::draw(const AppState& i_state, const StatusLineOffers& i_offers,
                      const ui::Look& i_look) {
  ui::StatusBar::begin("status", i_look);
  const FilesState& files = i_state.files;
  if (StreamUpdate::isShown(i_state.stream)) {
    streamed(i_state, i_look);
  } else if (files.open.empty()) {
    nothingOpen(i_state.stream, i_offers, i_look);
  } else {
    if (i_state.source) {
      item(i_state.source->title, i_look);
    }
    item(std::format("{} {}", Format::count(files.open.size()),
                     files.open.size() == 1U ? "file" : "files"),
         i_look);
    if (files.progress) {
      item(std::format("{} lines", Format::count(files.progress->lineCount)),
           i_look);
    }
    item(std::format("{} shown", Format::count(i_state.log.rows.rowCount)),
         i_look);
    problems(files, i_look);
    progress(i_state, i_look);
    if (std::holds_alternative<RowsSeeking>(i_state.log.rows.phase)) {
      item("Finding your line\u2026", i_look);
    }
    if (i_state.log.rows.scroll.following) {
      item("Following the newest line", i_look);
    }
  }
  // Also for a limit from the right-click menu, which opens no panel.
  if (i_state.time.problem) {
    item(std::format("Time filter: {}", i_state.time.problem->text), i_look,
         true);
  }
  if (i_state.forkNote) {
    item(*i_state.forkNote, i_look);
  }
  saved(i_state.save, i_look);
  const std::string copied = copyNote(i_state.copy);
  if (!copied.empty()) {
    item(copied, i_look);
  }
  ui::StatusBar::end();
}

}  // namespace iv::logcat
