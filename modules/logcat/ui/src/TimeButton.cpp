#include "iv/logcat/ui/TimeButton.h"

#include <imgui.h>

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "iv/logcat/app/time/TimeText.h"
#include "iv/logcat/app/time/TimeUpdate.h"
#include "iv/ui/Button.h"
#include "iv/ui/Dropdown.h"
#include "iv/ui/FieldButton.h"
#include "iv/ui/Icons.h"
#include "iv/ui/Text.h"
#include "iv/ui/TextField.h"

namespace iv::logcat {
namespace {

// The days are asked for at most this often while the log grows, in seconds.
constexpr double ASK_PAUSE = 0.2;

constexpr float NAME_WIDTH = 40.0F;
constexpr float DAY_WIDTH = 124.0F;
constexpr float CLOCK_WIDTH = 130.0F;
constexpr float PANEL_WIDTH =
    NAME_WIDTH + DAY_WIDTH + CLOCK_WIDTH + ui::SPACING_8 * 2.0F;

constexpr std::string_view HINT = "Example: 14:05 or 14:05:07.123";
constexpr std::string_view TOO_OLD =
    "The engine is too old for the time filter.";

// The text of the button. It owns what the spec points to.
struct ButtonText {
  std::string value;
  std::string tooltip;
};

ButtonText textOf(const TimeState& i_time) {
  const TimeLimits& limits = i_time.applied.limits;
  ButtonText text{TimeText::label(limits), TimeText::full(limits)};
  if (text.tooltip.empty()) {
    text.tooltip = "Show only the lines between two times";
  }
  return text;
}

ui::FieldButtonSpec specOf(const ButtonText& i_text, const TimeState& i_time) {
  return {.id = "time",
          .icon = ui::ICON_CLOCK,
          .value = i_text.value,
          .hint = "Time",
          .tooltip = i_text.tooltip,
          .wrong = i_time.problem.has_value()};
}

bool isWrong(const TimeState& i_time, const TimeSide i_side) {
  return i_time.problem && i_time.problem->side == i_side;
}

// One limit: its name, the day and the time.
void limit(const TimeSide i_side, const TimeState& i_time,
           const ui::Look& i_look, TimeMemory& o_memory,
           const mvu::Dispatch<TimeMsg>& i_dispatch) {
  const bool isFrom = i_side == TIME_SIDE_FROM;
  const TimeEntry& entry = isFrom ? i_time.entered.from : i_time.entered.to;
  const std::string_view none = isFrom ? "The start" : "The end";
  std::vector<ui::DropdownOption> options = {{.label = none, .italic = true}};
  std::optional<size_t> chosen;
  for (size_t index = 0U; index < i_time.days.size(); ++index) {
    options.push_back({.label = i_time.days[index], .groupStart = index == 0U});
    if (i_time.days[index] == entry.day) {
      chosen = index + 1U;
    }
  }
  if (entry.day.empty()) {
    chosen = 0U;
  }

  ImGui::PushID(i_side);
  const ImVec2 start = ImGui::GetCursorScreenPos();
  ui::Text::draw({.text = isFrom ? "From" : "To",
                  .kind = ui::TEXT_KIND_DIM,
                  .width = NAME_WIDTH},
                 i_look);
  ImGui::SetCursorScreenPos(ImVec2(start.x + NAME_WIDTH, start.y));
  if (const auto picked =
          ui::Dropdown::draw({.id = "day",
                              .label = entry.day.empty() ? none : entry.day,
                              .options = options,
                              .chosen = chosen,
                              .width = DAY_WIDTH,
                              .listWidth = DAY_WIDTH},
                             i_look)) {
    i_dispatch.send(TimeDayPicked{
        i_side, *picked == 0U ? std::string() : i_time.days.at(*picked - 1U)});
  }
  ImGui::SetCursorScreenPos(
      ImVec2(start.x + NAME_WIDTH + DAY_WIDTH + ui::SPACING_8, start.y));
  std::optional<PastedClock> pasted;
  if (o_memory.pasted && o_memory.pasted->side == i_side) {
    pasted = std::exchange(o_memory.pasted, std::nullopt);
  }
  std::optional<ui::TextFieldEdit> edit;
  if (pasted) {
    edit = {.text = pasted->clock, .cursor = pasted->clock.size()};
  }
  const ui::TextFieldResult typed =
      ui::TextField::draw({.id = "clock",
                           .value = entry.clock,
                           .hint = isFrom ? "00:00" : "23:59",
                           .wrong = isWrong(i_time, i_side),
                           .width = CLOCK_WIDTH,
                           .monospace = true,
                           .edit = edit},
                          i_look);
  // Escape closes the panel. Dear ImGui takes back what was typed with it, but
  // here that waits for the panel to open again.
  if (typed.changed && !ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    // Only into a field that had nothing in it: a text that the user has there
    // is never taken apart.
    auto stamp = TimeText::isBlank(entry.clock)
                     ? TimeText::readStamp(*typed.changed)
                     : std::nullopt;
    if (stamp) {
      o_memory.pasted = {i_side, stamp->clock};
      i_dispatch.send(TimeStampPasted{i_side, std::move(*stamp)});
    } else {
      i_dispatch.send(TimeClockEdited{i_side, *typed.changed});
    }
  }
  if (typed.entered) {
    i_dispatch.send(TimeApplyPressed{});
  }
  ImGui::PopID();
}

ui::TextSpec noteOf(const TimeButtonInput& i_input) {
  const TimeState& time = i_input.time;
  if (time.isTooOld) {
    return {.text = TOO_OLD, .kind = ui::TEXT_KIND_ERROR};
  }
  if (time.problem) {
    return {.text = time.problem->text, .kind = ui::TEXT_KIND_ERROR};
  }
  if (TimeUpdate::isOn(time) && i_input.isLogEmpty) {
    return {.text = "No line is between these times.",
            .kind = ui::TEXT_KIND_DIM};
  }
  return {.text = HINT, .kind = ui::TEXT_KIND_DIM};
}

void panel(const TimeButtonInput& i_input, const ui::Look& i_look,
           TimeMemory& o_memory, const mvu::Dispatch<TimeMsg>& i_dispatch) {
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0F, ui::SPACING_8));
  limit(TIME_SIDE_FROM, i_input.time, i_look, o_memory, i_dispatch);
  limit(TIME_SIDE_TO, i_input.time, i_look, o_memory, i_dispatch);
  ui::TextSpec note = noteOf(i_input);
  note.width = PANEL_WIDTH;
  ui::Text::draw(note, i_look);
  const TimeState& time = i_input.time;
  const bool isStaged = TimeUpdate::isStaged(time);
  if (ui::Button::draw({.id = "apply",
                        .label = "Apply",
                        .kind = ui::BUTTON_KIND_PRIMARY,
                        .disabled = time.isTooOld || !isStaged},
                       i_look)) {
    i_dispatch.send(TimeApplyPressed{});
  }
  ImGui::SameLine(0.0F, ui::SPACING_8);
  if (ui::Button::draw({.id = "clear",
                        .label = "Clear",
                        .disabled = !TimeUpdate::isOn(time) &&
                                    time.entered == TimeEntries{}},
                       i_look)) {
    i_dispatch.send(TimeClearPressed{});
  }
  // Last, so that the others keep their places as it comes and goes.
  if (isStaged) {
    ImGui::SameLine(0.0F, ui::SPACING_8);
    if (ui::Button::draw(
            {.id = "reset",
             .label = "Reset",
             .tooltip = "Go back to the times that are applied now"},
            i_look)) {
      i_dispatch.send(TimeRevertPressed{});
    }
  }
  ImGui::PopStyleVar();
}

// Asks for the days again once the log has grown. The seconds until it may.
std::optional<double> followDays(const uint64_t i_lineCount,
                                 TimeMemory& o_memory,
                                 const mvu::Dispatch<TimeMsg>& i_dispatch) {
  if (o_memory.lines == i_lineCount) {
    return std::nullopt;
  }
  const double waited = ImGui::GetTime() - o_memory.askedAt;
  if (waited < ASK_PAUSE) {
    return ASK_PAUSE - waited;
  }
  o_memory.lines = i_lineCount;
  o_memory.askedAt = ImGui::GetTime();
  i_dispatch.send(TimeDaysAsked{});
  return std::nullopt;
}

}  // namespace

float TimeButton::width(const TimeButtonInput& i_input,
                        const ui::Look& i_look) {
  const ButtonText text = textOf(i_input.time);
  ui::FieldButtonSpec spec = specOf(text, i_input.time);
  const float whole = ui::FieldButton::width(spec, i_look);
  if (whole <= i_input.room) {
    return whole;
  }
  spec.iconOnly = true;
  return ui::FieldButton::width(spec, i_look);
}

std::optional<double> TimeButton::draw(
    const TimeButtonInput& i_input, const ui::Look& i_look,
    TimeMemory& o_memory, const mvu::Dispatch<TimeMsg>& i_dispatch) {
  const ButtonText text = textOf(i_input.time);
  ui::FieldButtonSpec spec = specOf(text, i_input.time);
  spec.iconOnly = ui::FieldButton::width(spec, i_look) > i_input.room;
  const ui::FieldButtonResult button = ui::FieldButton::draw(
      spec, i_look, [&] { panel(i_input, i_look, o_memory, i_dispatch); });
  if (button.isCleared) {
    i_dispatch.send(TimeClearPressed{});
  }
  if (button.isOpened) {
    o_memory = {i_input.lineCount, ImGui::GetTime()};
    i_dispatch.send(TimePanelOpened{});
    return std::nullopt;
  }
  return button.isOpen ? followDays(i_input.lineCount, o_memory, i_dispatch)
                       : std::nullopt;
}

}  // namespace iv::logcat
