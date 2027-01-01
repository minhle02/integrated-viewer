#include "iv/logcat/ui/QuickFilterBar.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "iv/logcat/core/LogLine.h"
#include "iv/logcat/ui/Format.h"
#include "iv/ui/ButtonStrip.h"
#include "iv/ui/Icons.h"
#include "iv/ui/TextField.h"
#include "iv/ui/ToggleButton.h"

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
// The field that the user is in takes this much from the message at most, and
// leaves it this much. It is the same for each field: after a press on a field
// at the right of a wide one, the new wide one is still under the mouse.
constexpr float MOST_EXTRA = 360.0F;
constexpr float LEAST_MESSAGE = 60.0F;
constexpr float CASE_WIDTH = 30.0F;
// What is between and beside the fields: their buttons and the spaces.
constexpr float AROUND_FIELDS =
    CASE_WIDTH * 4.0F + ui::SPACING_2 * 4.0F + ui::SPACING_8 * 3.0F;

// The levels with a button. A Silent line is so rare that it has none.
constexpr std::array LEVELS = {LOG_LEVEL_VERBOSE, LOG_LEVEL_DEBUG,
                               LOG_LEVEL_INFO,    LOG_LEVEL_WARNING,
                               LOG_LEVEL_ERROR,   LOG_LEVEL_FATAL};

float levelsWidth() {
  return ui::ButtonStrip::width(static_cast<uint32_t>(LEVELS.size()));
}

constexpr std::array<const char*, 4> NAMES = {"PID", "TID", "Tag", "Message"};
constexpr std::array<std::optional<TextMatch> Predicate::*, 4> MEMBERS = {
    &Predicate::pid, &Predicate::tid, &Predicate::tag, &Predicate::message};

QuickEdited editedOf(const Predicate& i_quick) {
  return {i_quick.pid, i_quick.tid, i_quick.tag, i_quick.message};
}

void levels(const FiltersState& i_filters, const ui::Look& i_look,
            const mvu::Dispatch<FiltersMsg>& i_dispatch) {
  std::array<ui::StripButton, LEVELS.size()> buttons;
  for (size_t index = 0U; index < LEVELS.size(); ++index) {
    const LogLevel level = LEVELS.at(index);
    ui::StripButton& button = buttons.at(index);
    button.label = Format::level(level);
    button.on = (i_filters.quick.levels & (1U << level)) != 0U;
    if (level == LOG_LEVEL_WARNING) {
      button.mark = ui::MARK_COLOR_YELLOW;
    } else if (level == LOG_LEVEL_ERROR || level == LOG_LEVEL_FATAL) {
      button.mark = ui::MARK_COLOR_RED;
    }
  }
  if (const auto clicked =
          ui::ButtonStrip::draw({.id = "levels", .buttons = buttons}, i_look)) {
    i_dispatch.send(LevelToggled{LEVELS.at(*clicked)});
  }
}

// One quick field and its button for matching case.
void quickField(const size_t i_index, const float i_width,
                const QuickFilterInput& i_input, const ui::Look& i_look,
                QuickFilterMemory& o_memory, SuggestMemory& o_suggest,
                const mvu::Dispatch<FiltersMsg>& i_dispatch) {
  const FiltersState& filters = i_input.filters;
  const std::optional<TextMatch>& match = filters.quick.*MEMBERS.at(i_index);
  const auto* const rejected = std::get_if<FiltersRejected>(&filters.phase);
  const bool wrong = match && rejected != nullptr && !rejected->error.filterId;
  const bool matchCase =
      match ? !match->ignoreCase : filters.quickMatchCase.at(i_index);

  ImGui::PushID(static_cast<int>(i_index));
  const std::string_view text =
      match ? std::string_view(match->pattern) : std::string_view();
  const auto field = static_cast<SuggestField>(i_index);
  const std::optional<FieldReturn> back =
      FieldDropDown::before(field, text, i_input.suggester, o_suggest);
  const bool isPicked = back && back->isPick;
  const ui::TextFieldResult typed =
      ui::TextField::draw({.id = "quick",
                           .value = text,
                           .hint = NAMES.at(i_index),
                           .wrong = wrong,
                           .width = i_width,
                           .monospace = true,
                           .edit = FieldDropDown::editOf(back)},
                          i_look);
  const auto edit = [&](const std::string& i_text) {
    QuickEdited edited = editedOf(filters.quick);
    const std::array<std::optional<TextMatch>*, 4> fields = {
        &edited.pid, &edited.tid, &edited.tag, &edited.message};
    fields.at(i_index)->reset();
    if (!i_text.empty()) {
      *fields.at(i_index) = TextMatch{i_text, !matchCase};
    }
    i_dispatch.send(std::move(edited));
  };
  if (typed.changed) {
    edit(*typed.changed);
    o_memory.typedAt = ImGui::GetTime();
  }
  const DropOutcome dropped = FieldDropDown::draw(
      {.field = field,
       .text = typed.changed ? std::string_view(*typed.changed) : text,
       .recent = filters.keepsRecent ? &filters.recent.at(i_index) : nullptr,
       .suggester = i_input.suggester,
       .isPicked = isPicked},
      typed, i_look, o_suggest);
  if (dropped.picked) {
    edit(*dropped.picked);
  }
  if (isPicked || dropped.picked || dropped.entered || dropped.left) {
    i_dispatch.send(QuickCommitted{static_cast<QuickField>(i_index)});
    o_memory.typedAt.reset();
  }

  ImGui::SameLine(0.0F, ui::SPACING_2);
  if (QuickFilterBar::caseButton(matchCase, i_look)) {
    i_dispatch.send(QuickCaseSet{static_cast<QuickField>(i_index), !matchCase});
  }
  ImGui::PopID();
}

// The field that is to be wide now. The message has the most width already.
std::optional<SuggestField> wideOf(const SuggestMemory& i_suggest) {
  if (i_suggest.place && i_suggest.place->field < SUGGEST_FIELD_MESSAGE) {
    return i_suggest.place->field;
  }
  return std::nullopt;
}

// Whether the fields can move. A button that moves between the press and the
// release of the mouse would lose the click.
bool canMove() {
  return !ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
         !ImGui::IsMouseReleased(ImGuiMouseButton_Left);
}

void quickFields(const float i_room, const QuickFilterInput& i_input,
                 const ui::Look& i_look, QuickFilterMemory& o_memory,
                 SuggestMemory& o_suggest,
                 const mvu::Dispatch<FiltersMsg>& i_dispatch) {
  const float room = i_room - AROUND_FIELDS;
  // The tag gives way first, then PID and TID.
  const float tag = std::clamp(room - ID_WIDTH * 2.0F - WANTED_MESSAGE,
                               NARROWEST_TAG, TAG_WIDTH);
  const float id =
      std::clamp((room - tag - WANTED_MESSAGE) / 2.0F, NARROWEST_ID, ID_WIDTH);
  std::array<float, 4> widths = {
      id, id, tag, std::max(NARROWEST_MESSAGE, room - id * 2.0F - tag)};
  if (canMove()) {
    o_memory.wide = wideOf(o_suggest);
  }
  if (o_memory.wide) {
    float& message = widths[SUGGEST_FIELD_MESSAGE];
    const float extra = std::clamp(message - LEAST_MESSAGE, 0.0F, MOST_EXTRA);
    widths.at(*o_memory.wide) += extra;
    message -= extra;
  }
  for (size_t index = 0U; index < widths.size(); ++index) {
    if (index > 0U) {
      ImGui::SameLine(0.0F, ui::SPACING_8);
    }
    quickField(index, widths.at(index), i_input, i_look, o_memory, o_suggest,
               i_dispatch);
  }
}

}  // namespace

float QuickFilterBar::narrowest() {
  return NARROWEST_ID * 2.0F + NARROWEST_TAG + NARROWEST_MESSAGE +
         AROUND_FIELDS + ui::SPACING_8 + levelsWidth();
}

bool QuickFilterBar::caseButton(const bool i_on, const ui::Look& i_look) {
  return ui::ToggleButton::draw({.id = "case",
                                 .label = ui::ICON_CASE_SENSITIVE,
                                 .on = i_on,
                                 .tooltip = "Match case"},
                                i_look);
}

std::optional<double> QuickFilterBar::draw(
    const QuickFilterInput& i_input, const ui::Look& i_look,
    QuickFilterMemory& o_memory, SuggestMemory& o_suggest,
    const mvu::Dispatch<FiltersMsg>& i_dispatch) {
  quickFields(i_input.room - levelsWidth() - ui::SPACING_8, i_input, i_look,
              o_memory, o_suggest, i_dispatch);
  ImGui::SameLine(0.0F, ui::SPACING_8);
  levels(i_input.filters, i_look, i_dispatch);

  // The next frame has the new widths.
  const bool moves = o_memory.wide != wideOf(o_suggest) &&
                     !ImGui::IsMouseDown(ImGuiMouseButton_Left);
  const std::optional<double> soon =
      moves ? std::optional<double>(0.0) : std::nullopt;
  if (!o_memory.typedAt) {
    return soon;
  }
  const double waited = ImGui::GetTime() - *o_memory.typedAt;
  if (waited < PAUSE) {
    return soon.value_or(PAUSE - waited);
  }
  // A text that is held waits for Enter, a pick or leaving the field.
  if (i_input.suggester == nullptr || !i_input.suggester->isHeld()) {
    i_dispatch.send(QuickApplyPressed{});
  }
  o_memory.typedAt.reset();
  return soon;
}

}  // namespace iv::logcat
