#include "iv/logcat/ui/TopBar.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/app/RecentMatch.h"
#include "iv/logcat/app/filters/FilterChanges.h"
#include "iv/logcat/app/save/SaveUpdate.h"
#include "iv/logcat/app/stream/StreamUpdate.h"
#include "iv/logcat/core/LogLine.h"
#include "iv/logcat/ui/Format.h"
#include "iv/logcat/ui/StreamControls.h"
#include "iv/ui/Button.h"
#include "iv/ui/Dropdown.h"
#include "iv/ui/Icons.h"
#include "iv/ui/SegmentedControl.h"
#include "iv/ui/Suggestions.h"
#include "iv/ui/TextField.h"
#include "iv/ui/ToggleButton.h"
#include "iv/ui/Toolbar.h"

namespace iv::logcat {
namespace {

// Open files, and Save under it, are as wide as each other.
constexpr float FILE_BUTTON_WIDTH = 96.0F;
constexpr float NARROWEST_MESSAGE = 100.0F;
constexpr float CASE_WIDTH = 30.0F;
// The group of the theme: the three modes side by side take 114, and the
// drop-down under them is a little wider.
constexpr float THEME_GROUP_WIDTH = 140.0F;
// The looks the user can choose from. Dark and light are chosen apart.
constexpr std::array<ui::DropdownOption, 1> THEME_NAMES = {
    ui::DropdownOption{.label = "Default"}};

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
  const ui::TextFieldResult typed = ui::TextField::draw(
      {.id = "search",
       .value = entered.pattern,
       .hint = regex ? "Search the whole line with a regex, Enter searches"
                     : "Fuzzy word search of the line, Enter searches",
       .wrong = i_input.search.refusal.has_value(),
       .width = std::max(NARROWEST_MESSAGE,
                         i_room - CASE_WIDTH * 2.0F - ui::SPACING_2 * 2.0F),
       .monospace = true,
       .focus = std::exchange(o_memory.focusSearch, false)},
      i_look);
  if (typed.changed) {
    i_output.search.send(SearchEdited{{*typed.changed, entered.ignoreCase}});
  }
  // The text that the drop-down compares is the one just typed, as the state
  // has it only after this frame.
  const DropOutcome dropped =
      RecentDropDown::draw(SUGGEST_FIELD_SEARCH, typed,
                           typed.changed ? std::string_view(*typed.changed)
                                         : std::string_view(entered.pattern),
                           i_input.search.recent, i_look, o_memory.suggest);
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

// Saves the log of the stream that is running.
void saveButton(const TopBarInput& i_input, const ui::Look& i_look,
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
  if (ui::Button::draw({.id = "save",
                        .icon = ui::ICON_SAVE,
                        .label = "Save",
                        .disabled = !saves || !streaming || busy,
                        .tooltip = why,
                        .width = FILE_BUTTON_WIDTH},
                       i_look)) {
    i_output.save.send(
        SavePressed{VolumeFiles{stream.file.volume, {stream.file.path}}});
  }
}

// The theme: the choice of the mode in the first row, and under it the look.
void themeGroup(const ui::Look& i_look, TopBarMemory& o_memory) {
  ImGui::BeginGroup();
  const ImVec2 start = ImGui::GetCursorScreenPos();
  constexpr std::array<std::string_view, THEME_CHOICE_MAX> MODES = {
      ui::ICON_MONITOR, ui::ICON_MOON, ui::ICON_SUN};
  if (const auto mode = ui::SegmentedControl::draw(
          {.id = "theme", .labels = MODES, .chosen = o_memory.theme}, i_look)) {
    o_memory.theme = static_cast<ThemeChoice>(*mode);
  }
  ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + ui::TOOLBAR_ROW_STEP));
  const std::string label =
      std::format("Theme: {}", THEME_NAMES.at(o_memory.themeName).label);
  if (const auto picked = ui::Dropdown::draw({.id = "theme-name",
                                              .label = label,
                                              .options = THEME_NAMES,
                                              .chosen = o_memory.themeName,
                                              .width = THEME_GROUP_WIDTH,
                                              .listWidth = THEME_GROUP_WIDTH},
                                             i_look)) {
    o_memory.themeName = *picked;
  }
  ImGui::EndGroup();
}

// The quick filter and the levels in the first row, and the search under them.
// Both rows are i_room wide.
std::optional<double> filterGroup(const float i_room,
                                  const TopBarInput& i_input,
                                  const ui::Look& i_look,
                                  TopBarMemory& o_memory,
                                  const TopBarOutput& i_output) {
  ImGui::BeginGroup();
  const ImVec2 start = ImGui::GetCursorScreenPos();
  const std::optional<double> pause =
      QuickFilterBar::draw({i_input.filters, i_room}, i_look, o_memory.quick,
                           o_memory.suggest, i_output.filters);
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
  // Under it, what is done with the log of a stream.
  ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + ui::TOOLBAR_ROW_STEP));
  saveButton(i_input, i_look, i_output);
  ImGui::EndGroup();

  if (i_input.devices != DEVICE_CONTROLS_NONE) {
    ui::Toolbar::divider(i_look, ROWS);
    ImGui::BeginGroup();
    if (StreamControls::draw({.stream = i_input.stream,
                              .following = i_input.following,
                              .controls = i_input.devices,
                              .newWindow = i_input.newWindow,
                              .canFork = i_input.canFork},
                             i_look, i_output.stream)) {
      i_output.app.send(NewWindowPressed{});
    }
    ImGui::EndGroup();
  }

  ui::Toolbar::divider(i_look, ROWS);
  // The filters take what the others leave: the divider, the theme and the
  // space at the right end.
  const float theme = i_input.themeChoice
                          ? THEME_GROUP_WIDTH + ui::SPACING_12 * 2.0F + 1.0F
                          : 0.0F;
  const float room = ImGui::GetContentRegionAvail().x - theme - ui::SPACING_8;
  const std::optional<double> pause =
      filterGroup(room, i_input, i_look, o_memory, i_output);

  if (i_input.themeChoice) {
    ui::Toolbar::divider(i_look, ROWS);
    themeGroup(i_look, o_memory);
  }
  ui::Toolbar::end();

  return pause;
}

}  // namespace iv::logcat
