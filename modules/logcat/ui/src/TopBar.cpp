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

// How long typing must stop before the quick filter applies by itself.
constexpr double PAUSE = 0.5;

constexpr float ID_WIDTH = 72.0F;
constexpr float TAG_WIDTH = 160.0F;
// Where room is short, PID, TID and tag give up width to the message.
constexpr float NARROWEST_ID = 52.0F;
constexpr float NARROWEST_TAG = 96.0F;
constexpr float WANTED_MESSAGE = 160.0F;
constexpr float NARROWEST_MESSAGE = 100.0F;
constexpr float CASE_WIDTH = 30.0F;
// Open files, and Save under it, are as wide as each other.
constexpr float FILE_BUTTON_WIDTH = 96.0F;
// The group of the theme: the three modes side by side take 114, and the
// drop-down under them is a little wider.
constexpr float THEME_GROUP_WIDTH = 140.0F;
// The seven level buttons, as wide as ToggleButton makes them, and the space
// between them.
constexpr float LEVEL_WIDTH = 28.0F;
constexpr float LEVELS_WIDTH = LEVEL_WIDTH * 7.0F + ui::SPACING_2 * 6.0F;

// The looks the user can choose from. Dark and light are chosen apart.
constexpr std::array<ui::DropdownOption, 1> THEME_NAMES = {
    ui::DropdownOption{.label = "Default"}};

constexpr std::array<const char*, 4> NAMES = {"PID", "TID", "Tag", "Message"};
constexpr std::array<std::optional<TextMatch> Predicate::*, 4> MEMBERS = {
    &Predicate::pid, &Predicate::tid, &Predicate::tag, &Predicate::message};

// What the drop-down of a field asks of the bar, after one frame.
struct DropOutcome {
  // A value was chosen: Enter on a selected row, or a click on a row.
  std::optional<std::string> picked;
  // Enter was pressed in the field.
  bool entered = false;
  // The user left the field: Enter, Escape, the Tab key, or a click outside.
  bool left = false;
};

constexpr std::string_view EMPTY_WITH_TEXT =
    "Enter or click outside to keep this value";
constexpr std::string_view EMPTY_NO_TEXT = "No recent values";

// The row that Down and Up choose, from the one chosen now.
std::optional<size_t> moved(const std::optional<size_t> i_selected,
                            const size_t i_count) {
  if (i_count == 0U) {
    return std::nullopt;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
    return i_selected ? std::min(*i_selected + 1U, i_count - 1U) : 0U;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_UpArrow) && i_selected) {
    return *i_selected == 0U ? std::nullopt
                             : std::optional<size_t>(*i_selected - 1U);
  }
  return i_selected && *i_selected >= i_count ? std::nullopt : i_selected;
}

// The drop-down of one field, called right after the field is drawn. It opens
// while the field has the keyboard, and keeps the choice of the keys.
DropOutcome dropDown(const SuggestField i_field,
                     const ui::TextFieldResult& i_typed,
                     const std::string_view i_query,
                     const RecentValues& i_recent, const ui::Look& i_look,
                     TopBarMemory& o_memory) {
  if (i_typed.activated || i_typed.changed) {
    o_memory.open = i_field;
    o_memory.keyboard = true;
    o_memory.selected.reset();
  }
  DropOutcome outcome;
  outcome.entered = i_typed.entered;
  bool pressed = false;
  if (o_memory.open == i_field) {
    const std::vector<Suggestion> found =
        RecentMatch::suggest(i_recent, i_query);
    if (o_memory.keyboard) {
      o_memory.selected = moved(o_memory.selected, found.size());
    }
    std::vector<ui::SuggestionRow> rows;
    rows.reserve(found.size());
    for (const Suggestion& suggestion : found) {
      rows.push_back({i_recent[suggestion.index], suggestion.marks,
                      suggestion.distance > 0U});
    }
    const ui::SuggestionsResult drawn = ui::Suggestions::draw(
        {.id =
             i_field == SUGGEST_FIELD_SEARCH ? "search-recent" : "quick-recent",
         .rows = rows,
         .selected = o_memory.selected,
         .empty = i_query.empty() ? EMPTY_NO_TEXT : EMPTY_WITH_TEXT},
        i_look);
    pressed = drawn.pressed;
    if (drawn.picked) {
      outcome.picked = i_recent[found[*drawn.picked].index];
    } else if (i_typed.entered && o_memory.selected &&
               *o_memory.selected < found.size()) {
      outcome.picked = i_recent[found[*o_memory.selected].index];
    }
  }
  if (i_typed.left) {
    if (o_memory.open == i_field) {
      o_memory.keyboard = false;
    }
    // Dear ImGui takes the keyboard from the field at a press of the mouse.
    // That is not leaving it when the press is on the drop-down.
    outcome.left = !pressed;
  }
  const bool closes = outcome.picked.has_value() || outcome.left ||
                      (o_memory.open == i_field && !o_memory.keyboard &&
                       !ImGui::IsMouseDown(ImGuiMouseButton_Left) && !pressed);
  if (closes && o_memory.open == i_field) {
    o_memory.open.reset();
    o_memory.selected.reset();
  }
  return outcome;
}

QuickEdited editedOf(const Predicate& i_quick) {
  return {i_quick.pid, i_quick.tid, i_quick.tag, i_quick.message};
}

bool caseButton(const bool i_on, const ui::Look& i_look) {
  return ui::ToggleButton::draw({.id = "case",
                                 .label = ui::ICON_CASE_SENSITIVE,
                                 .on = i_on,
                                 .tooltip = "Match case"},
                                i_look);
}

void levels(const FiltersState& i_filters, const ui::Look& i_look,
            const mvu::Dispatch<FiltersMsg>& i_dispatch) {
  for (uint8_t level = LOG_LEVEL_VERBOSE; level < LOG_LEVEL_MAX; ++level) {
    std::optional<ui::MarkColor> mark;
    if (level == LOG_LEVEL_WARNING) {
      mark = ui::MARK_COLOR_YELLOW;
    } else if (level == LOG_LEVEL_ERROR || level == LOG_LEVEL_FATAL) {
      mark = ui::MARK_COLOR_RED;
    }
    ImGui::PushID(level);
    if (level > LOG_LEVEL_VERBOSE) {
      ImGui::SameLine(0.0F, ui::SPACING_2);
    }
    if (ui::ToggleButton::draw(
            {.id = "level",
             .label = Format::level(level),
             .on = (i_filters.quick.levels & (1U << level)) != 0U,
             .mark = mark},
            i_look)) {
      i_dispatch.send(LevelToggled{static_cast<LogLevel>(level)});
    }
    ImGui::PopID();
  }
}

// One quick field and its button for matching case.
void quickField(const size_t i_index, const float i_width,
                const TopBarInput& i_input, const ui::Look& i_look,
                TopBarMemory& o_memory, const TopBarOutput& i_output) {
  const std::optional<TextMatch>& match =
      i_input.filters.quick.*MEMBERS.at(i_index);
  const auto* const rejected =
      std::get_if<FiltersRejected>(&i_input.filters.phase);
  const bool wrong = match && rejected != nullptr && !rejected->error.filterId;
  const bool matchCase =
      match ? !match->ignoreCase : o_memory.matchCase.at(i_index);

  ImGui::PushID(static_cast<int>(i_index));
  const std::string_view text =
      match ? std::string_view(match->pattern) : std::string_view();
  const ui::TextFieldResult typed =
      ui::TextField::draw({.id = "quick",
                           .value = text,
                           .hint = NAMES.at(i_index),
                           .wrong = wrong,
                           .width = i_width,
                           .monospace = true},
                          i_look);
  const auto edit = [&](const std::string& i_text) {
    QuickEdited edited = editedOf(i_input.filters.quick);
    const std::array<std::optional<TextMatch>*, 4> fields = {
        &edited.pid, &edited.tid, &edited.tag, &edited.message};
    fields.at(i_index)->reset();
    if (!i_text.empty()) {
      *fields.at(i_index) = TextMatch{i_text, !matchCase};
    }
    i_output.filters.send(std::move(edited));
    o_memory.matchCase.at(i_index) = matchCase;
  };
  if (typed.changed) {
    edit(*typed.changed);
    o_memory.typedAt = ImGui::GetTime();
  }
  const DropOutcome dropped =
      dropDown(static_cast<SuggestField>(i_index), typed,
               typed.changed ? std::string_view(*typed.changed) : text,
               i_input.filters.recent.at(i_index), i_look, o_memory);
  if (dropped.picked) {
    edit(*dropped.picked);
  }
  if (dropped.picked || dropped.entered || dropped.left) {
    i_output.filters.send(QuickCommitted{static_cast<QuickField>(i_index)});
    o_memory.typedAt.reset();
  }

  ImGui::SameLine(0.0F, ui::SPACING_2);
  if (caseButton(matchCase, i_look)) {
    o_memory.matchCase.at(i_index) = !matchCase;
    if (match) {
      QuickEdited edited = editedOf(i_input.filters.quick);
      const std::array<std::optional<TextMatch>*, 4> fields = {
          &edited.pid, &edited.tid, &edited.tag, &edited.message};
      *fields.at(i_index) = TextMatch{match->pattern, matchCase};
      i_output.filters.send(std::move(edited));
      i_output.filters.send(QuickApplyPressed{});
    }
  }
  ImGui::PopID();
}

void quickFields(const float i_room, const TopBarInput& i_input,
                 const ui::Look& i_look, TopBarMemory& o_memory,
                 const TopBarOutput& i_output) {
  const float around =
      CASE_WIDTH * 4.0F + ui::SPACING_2 * 4.0F + ui::SPACING_8 * 3.0F;
  const float room = i_room - around;
  // The tag gives way first, then PID and TID.
  const float tag = std::clamp(room - ID_WIDTH * 2.0F - WANTED_MESSAGE,
                               NARROWEST_TAG, TAG_WIDTH);
  const float id =
      std::clamp((room - tag - WANTED_MESSAGE) / 2.0F, NARROWEST_ID, ID_WIDTH);
  const std::array<float, 4> widths = {
      id, id, tag, std::max(NARROWEST_MESSAGE, room - id * 2.0F - tag)};
  for (size_t index = 0U; index < widths.size(); ++index) {
    if (index > 0U) {
      ImGui::SameLine(0.0F, ui::SPACING_8);
    }
    quickField(index, widths.at(index), i_input, i_look, o_memory, i_output);
  }
}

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
                     : "Search the whole line, Enter searches",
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
      dropDown(SUGGEST_FIELD_SEARCH, typed,
               typed.changed ? std::string_view(*typed.changed)
                             : std::string_view(entered.pattern),
               i_input.search.recent, i_look, o_memory);
  if (dropped.picked) {
    i_output.search.send(SearchEdited{{*dropped.picked, entered.ignoreCase}});
  }
  if (dropped.picked || dropped.entered) {
    i_output.search.send(SearchPressed{});
  }
  ImGui::SameLine(0.0F, ui::SPACING_2);
  if (caseButton(!entered.ignoreCase, i_look)) {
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
void filterGroup(const float i_room, const TopBarInput& i_input,
                 const ui::Look& i_look, TopBarMemory& o_memory,
                 const TopBarOutput& i_output) {
  ImGui::BeginGroup();
  const ImVec2 start = ImGui::GetCursorScreenPos();
  quickFields(i_room - LEVELS_WIDTH - ui::SPACING_8, i_input, i_look, o_memory,
              i_output);
  ImGui::SameLine(0.0F, ui::SPACING_8);
  levels(i_input.filters, i_look, i_output.filters);
  ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + ui::TOOLBAR_ROW_STEP));
  searchField(i_room, i_input, i_look, o_memory, i_output);
  ImGui::EndGroup();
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

  if (i_input.offersDevices) {
    ui::Toolbar::divider(i_look, ROWS);
    ImGui::BeginGroup();
    StreamControls::draw({i_input.stream, i_input.following}, i_look,
                         i_output.stream);
    ImGui::EndGroup();
  }

  ui::Toolbar::divider(i_look, ROWS);
  // The filters take what the others leave: the divider, the theme and the
  // space at the right end.
  const float room = ImGui::GetContentRegionAvail().x - THEME_GROUP_WIDTH -
                     ui::SPACING_12 * 2.0F - 1.0F - ui::SPACING_8;
  filterGroup(room, i_input, i_look, o_memory, i_output);

  ui::Toolbar::divider(i_look, ROWS);
  themeGroup(i_look, o_memory);
  ui::Toolbar::end();

  if (!o_memory.typedAt) {
    return std::nullopt;
  }
  const double waited = ImGui::GetTime() - *o_memory.typedAt;
  if (waited < PAUSE) {
    return PAUSE - waited;
  }
  i_output.filters.send(QuickApplyPressed{});
  o_memory.typedAt.reset();
  return std::nullopt;
}

}  // namespace iv::logcat
