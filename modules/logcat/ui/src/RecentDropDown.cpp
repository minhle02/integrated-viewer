#include "iv/logcat/ui/RecentDropDown.h"

#include <imgui.h>

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "iv/logcat/app/RecentMatch.h"
#include "iv/ui/Suggestions.h"

namespace iv::logcat {
namespace {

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

}  // namespace

DropOutcome RecentDropDown::draw(const SuggestField i_field,
                                 const ui::TextFieldResult& i_typed,
                                 const std::string_view i_query,
                                 const RecentValues& i_recent,
                                 const ui::Look& i_look,
                                 SuggestMemory& o_memory) {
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

}  // namespace iv::logcat
