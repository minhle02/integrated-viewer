#include "iv/logcat/ui/TopBar.h"

#include <imgui.h>

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/app/filters/FilterChanges.h"
#include "iv/logcat/app/save/SaveUpdate.h"
#include "iv/logcat/app/stream/StreamUpdate.h"
#include "iv/logcat/core/LogLine.h"
#include "iv/logcat/ui/Format.h"
#include "iv/logcat/ui/StreamControls.h"
#include "iv/ui/Button.h"
#include "iv/ui/Icons.h"
#include "iv/ui/TextField.h"
#include "iv/ui/ToggleButton.h"
#include "iv/ui/Toolbar.h"

namespace iv::logcat {
namespace {

// Open files, and Save under it, are as wide as each other.
constexpr float FILE_BUTTON_WIDTH = 96.0F;
constexpr float NARROWEST_MESSAGE = 100.0F;
constexpr float CASE_WIDTH = 30.0F;

bool regexButton(const bool i_on, const ui::Look& i_look) {
  return ui::ToggleButton::draw({.id = "regex",
                                 .label = "Re",
                                 .on = i_on,
                                 .tooltip = "Regular expression"},
                                i_look);
}

void searchField(const float i_room, const TopBarInput& i_input,
                 const ui::Look& i_look, TopBarMemory& o_memory,
                 const TopBarOutput& i_output) {
  const TextMatch& entered = i_input.search.entered;
  const bool regex = i_input.search.regex;
  const std::optional<FieldReturn> back = FieldDropDown::before(
      SUGGEST_FIELD_SEARCH, entered.pattern, nullptr, o_memory.suggest);
  const ui::TextFieldResult typed = ui::TextField::draw(
      {.id = "search",
       .value = entered.pattern,
       .hint = regex ? "Search the whole line with a regex, Enter searches"
                     : "Fuzzy word search of the line, Enter searches",
       .wrong = i_input.search.refusal.has_value(),
       .width = std::max(NARROWEST_MESSAGE,
                         i_room - CASE_WIDTH * 2.0F - ui::SPACING_2 * 2.0F),
       .monospace = true,
       .focus = std::exchange(o_memory.focusSearch, false),
       .edit = FieldDropDown::editOf(back)},
      i_look);
  if (typed.changed) {
    i_output.search.send(SearchEdited{{*typed.changed, entered.ignoreCase}});
  }
  // The text that the drop-down compares is the one just typed, as the state
  // has it only after this frame.
  const DropOutcome dropped = FieldDropDown::draw(
      {.field = SUGGEST_FIELD_SEARCH,
       .text = typed.changed ? std::string_view(*typed.changed)
                             : std::string_view(entered.pattern),
       .recent = i_input.search.keepsRecent ? &i_input.search.recent : nullptr},
      typed, i_look, o_memory.suggest);
  if (dropped.picked) {
    i_output.search.send(SearchEdited{{*dropped.picked, entered.ignoreCase}});
  }
  if (dropped.picked || dropped.entered) {
    i_output.search.send(SearchPressed{});
  }
  ImGui::SameLine(0.0F, ui::SPACING_2);
  if (QuickFilterBar::caseButton(!entered.ignoreCase, i_look)) {
    i_output.search.send(SearchEdited{{entered.pattern, !entered.ignoreCase}});
  }
  ImGui::SameLine(0.0F, ui::SPACING_2);
  if (regexButton(regex, i_look)) {
    i_output.search.send(SearchRegexSet{!regex});
  }
}

// Ctrl+F, which is ⌘F on macOS, goes to the search field, which is always
// there.
void searchKey(TopBarMemory& o_memory) {
  // On macOS Dear ImGui reports ⌘ as Ctrl.
  if (!ImGui::GetIO().KeyCtrl || !ImGui::IsKeyPressed(ImGuiKey_F, false)) {
    return;
  }
  // A dialog takes all the keys while it is there.
  if (ImGui::IsPopupOpen(
          "", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
    return;
  }
  o_memory.focusSearch = true;
}

// Draws Save. i_why says what it does, or why it is off. True: it was pressed.
bool saveButton(const bool i_off, const char* const i_why,
                const ui::Look& i_look) {
  return ui::Button::draw({.id = "save",
                           .icon = ui::ICON_SAVE,
                           .label = "Save",
                           .disabled = i_off,
                           .tooltip = i_why,
                           .width = FILE_BUTTON_WIDTH},
                          i_look);
}

// Saves the log of a source, in the way of the source.
void saveSource(const ShownSource& i_source, const TopBarInput& i_input,
                const ui::Look& i_look, const TopBarOutput& i_output) {
  const bool busy = SaveUpdate::isBusy(i_input.save);
  if (saveButton(!i_source.canSave || busy,
                 !i_source.canSave ? "This log cannot be saved here"
                 : busy            ? "Saving\u2026"
                                   : "Save this log",
                 i_look)) {
    i_output.save.send(
        SaveSourcePressed{{i_source.source, i_input.files.open}});
  }
}

// Saves the log of the stream that is running.
void saveStream(const TopBarInput& i_input, const ui::Look& i_look,
                const TopBarOutput& i_output) {
  const StreamState& stream = i_input.stream;
  const bool streaming =
      StreamUpdate::isActive(stream) && !stream.file.path.empty();
  const bool busy = SaveUpdate::isBusy(i_input.save);
  const bool saves =
      SaveUpdate::kindOf(i_input.save, ports::VOLUME_ID_CAPTURES) !=
      SAVE_KIND_NONE;
  const char* why = "Save the log of this stream to a file";
  if (!saves) {
    why = "Saving is not available on this page";
  } else if (!streaming) {
    why = "Saving is possible while a stream is running";
  } else if (busy) {
    why = "Saving\u2026";
  }
  if (saveButton(!saves || !streaming || busy, why, i_look)) {
    i_output.save.send(
        SavePressed{VolumeFiles{stream.file.volume, {stream.file.path}}});
  }
}

// The time filter, the quick filter and the levels in the first row, and the
// search under them. Both rows are i_room wide.
std::optional<double> filterGroup(const float i_room,
                                  const TopBarInput& i_input,
                                  const ui::Look& i_look,
                                  TopBarMemory& o_memory,
                                  const TopBarOutput& i_output) {
  ImGui::BeginGroup();
  const ImVec2 start = ImGui::GetCursorScreenPos();
  const TimeButtonInput time{
      i_input.time, i_input.lineCount, i_input.isLogEmpty,
      i_room - QuickFilterBar::narrowest() - ui::SPACING_8};
  const float taken = TimeButton::width(time, i_look) + ui::SPACING_8;
  const std::optional<double> days =
      TimeButton::draw(time, i_look, o_memory.time, i_output.time);
  ImGui::SetCursorScreenPos(ImVec2(start.x + taken, start.y));
  std::optional<double> pause = QuickFilterBar::draw(
      {i_input.filters, i_room - taken, i_input.suggester}, i_look,
      o_memory.quick, o_memory.suggest, i_output.filters);
  if (days) {
    pause = std::min(pause.value_or(*days), *days);
  }
  ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + ui::TOOLBAR_ROW_STEP));
  searchField(i_room, i_input, i_look, o_memory, i_output);
  ImGui::EndGroup();
  return pause;
}

}  // namespace

std::optional<double> TopBar::draw(const TopBarInput& i_input,
                                   const ui::Look& i_look,
                                   TopBarMemory& o_memory,
                                   const TopBarOutput& i_output) {
  constexpr uint32_t ROWS = 2U;
  searchKey(o_memory);
  ui::Toolbar::begin("top", i_look, ROWS);

  ImGui::BeginGroup();
  const ImVec2 start = ImGui::GetCursorScreenPos();
  if (ui::Button::draw({.id = "open",
                        .icon = ui::ICON_FOLDER_OPEN,
                        .label = "Open files",
                        .width = FILE_BUTTON_WIDTH},
                       i_look)) {
    i_output.files.send(FilesBrowsePressed{});
  }
  // Under it, what is done with the log of a stream or of a source.
  ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + ui::TOOLBAR_ROW_STEP));
  if (i_input.source) {
    saveSource(*i_input.source, i_input, i_look, i_output);
  } else {
    saveStream(i_input, i_look, i_output);
  }
  ImGui::EndGroup();

  if (i_input.devices) {
    ui::Toolbar::divider(i_look, ROWS);
    ImGui::BeginGroup();
    if (StreamControls::draw({.stream = i_input.stream,
                              .following = i_input.following,
                              .newWindow = i_input.newWindow,
                              .canFork = i_input.canFork},
                             i_look, i_output.stream)) {
      i_output.app.send(NewWindowPressed{});
    }
    ImGui::EndGroup();
  }

  ui::Toolbar::divider(i_look, ROWS);
  // The filters take what the others leave, but the space at the right end.
  const float room = ImGui::GetContentRegionAvail().x - ui::SPACING_8;
  const std::optional<double> pause =
      filterGroup(room, i_input, i_look, o_memory, i_output);
  ui::Toolbar::end();

  return pause;
}

}  // namespace iv::logcat
