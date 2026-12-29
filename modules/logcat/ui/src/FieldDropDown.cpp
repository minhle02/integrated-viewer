#include "iv/logcat/ui/FieldDropDown.h"

#include <imgui.h>

#include <algorithm>
#include <utility>
#include <vector>

#include "iv/logcat/ui/RecentRows.h"
#include "iv/ui/Suggestions.h"

namespace iv::logcat {
namespace {

constexpr std::string_view EMPTY_WITH_TEXT =
    "Enter or click outside to keep this value";
constexpr std::string_view EMPTY_NO_TEXT = "No recent values";
// Over the recent values, when rows of the suggester are under them.
constexpr std::string_view RECENT_HEADING = "Recent values";

// Dear ImGui gives the keyboard in the frame after it was asked to. One more is
// for a frame in which something else took it.
constexpr uint8_t FRAMES_TO_RETURN = 3U;

FieldText textOf(const SuggestPlace& i_place, const std::string_view i_text) {
  return {static_cast<QuickField>(i_place.field), i_text, i_place.cursor};
}

bool isQuick(const SuggestField i_field) {
  return i_field < SUGGEST_FIELD_SEARCH;
}

// Where the user is, if that is in this field. Null if not.
SuggestPlace* placeIn(SuggestMemory& o_memory, const SuggestField i_field) {
  return o_memory.place && o_memory.place->field == i_field ? &*o_memory.place
                                                            : nullptr;
}

void giveBack(SuggestMemory& o_memory) {
  o_memory.regains = true;
  o_memory.returning = FRAMES_TO_RETURN;
}

void close(SuggestMemory& o_memory) {
  o_memory.open.reset();
  o_memory.selected.reset();
}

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
  return i_selected;
}

// Keeps the choice of the keys. Whether they have just moved it.
bool choose(const std::vector<ui::SuggestionRow>& i_rows,
            SuggestMemory& o_memory) {
  // Rows can come and go while the drop-down is open.
  if (o_memory.selected &&
      (*o_memory.selected >= i_rows.size() ||
       i_rows[*o_memory.selected].text != o_memory.selectedText)) {
    o_memory.selected.reset();
  }
  if (!o_memory.keyboard) {
    return false;
  }
  const std::optional<size_t> before = o_memory.selected;
  o_memory.selected = moved(before, i_rows.size());
  if (o_memory.selected) {
    o_memory.selectedText = i_rows[*o_memory.selected].text;
  }
  return o_memory.selected != before;
}

void addRows(const FieldGroup& i_group, const std::string_view i_heading,
             std::vector<ui::SuggestionRow>& o_rows) {
  for (size_t at = 0U; at < i_group.rows.size(); ++at) {
    const FieldRow& row = i_group.rows[at];
    o_rows.push_back({.text = row.text,
                      .heading = at == 0U ? i_heading : std::string_view(),
                      .detail = row.detail,
                      .marks = row.marks,
                      .guess = row.guess,
                      .indent = row.indent});
  }
}

// What happened in the drop-down in one frame.
struct Drawn {
  bool pressed = false;
  std::optional<std::string> recent;
  // A row of the suggester, counted through its groups.
  std::optional<size_t> suggested;
};

Drawn drawList(const FieldDropSpec& i_spec, const bool i_entered,
               const ui::Look& i_look, SuggestMemory& o_memory) {
  static const FieldRows none;
  const FieldRows& suggested =
      i_spec.suggester != nullptr ? i_spec.suggester->rows() : none;
  const FieldGroup recent = i_spec.recent != nullptr
                                ? RecentRows::of(*i_spec.recent, i_spec.text)
                                : FieldGroup();
  const bool alone = std::ranges::all_of(
      suggested.groups,
      [](const FieldGroup& i_group) { return i_group.rows.empty(); });
  std::vector<ui::SuggestionRow> rows;
  addRows(recent, alone ? std::string_view() : RECENT_HEADING, rows);
  for (const FieldGroup& group : suggested.groups) {
    addRows(group, group.heading, rows);
  }
  const bool revealed = choose(rows, o_memory);

  Drawn drawn;
  if (rows.empty() && suggested.note.empty() && i_spec.recent == nullptr) {
    return drawn;
  }
  const ui::SuggestionsResult result = ui::Suggestions::draw(
      {.id =
           i_spec.field == SUGGEST_FIELD_SEARCH ? "search-drop" : "field-drop",
       .rows = rows,
       .selected = o_memory.selected,
       .reveal = revealed,
       .empty = i_spec.text.empty() ? EMPTY_NO_TEXT : EMPTY_WITH_TEXT,
       .note = suggested.note},
      i_look);
  drawn.pressed = result.pressed;
  const std::optional<size_t> picked =
      result.picked ? result.picked
                    : (i_entered ? o_memory.selected : std::nullopt);
  if (picked && *picked < recent.rows.size()) {
    drawn.recent = recent.rows[*picked].text;
  } else if (picked) {
    drawn.suggested = *picked - recent.rows.size();
  }
  return drawn;
}

// Keeps where the user is, and opens the drop-down for a field that was gone to
// or typed in.
void follow(const FieldDropSpec& i_spec, const ui::TextFieldResult& i_typed,
            SuggestMemory& o_memory) {
  const bool isHere = placeIn(o_memory, i_spec.field) != nullptr;
  const bool returned = isHere && o_memory.returning > 0U;
  if (i_typed.active) {
    if (!isHere) {
      o_memory.regains = false;
    }
    o_memory.place = SuggestPlace{i_spec.field, i_typed.cursor};
    o_memory.returning = 0U;
  } else if (returned) {
    --o_memory.returning;
  }
  if (i_spec.isPicked) {
    if (o_memory.open == i_spec.field) {
      close(o_memory);
    }
  } else if ((i_typed.activated && !returned) || i_typed.changed) {
    o_memory.open = i_spec.field;
    o_memory.keyboard = true;
    o_memory.selected.reset();
  } else if (i_typed.activated && o_memory.open == i_spec.field) {
    o_memory.keyboard = true;
  }
}

}  // namespace

std::optional<FieldReturn> FieldDropDown::before(
    const SuggestField i_field, const std::string_view i_text,
    FieldSuggester* const i_suggester, SuggestMemory& o_memory) {
  SuggestPlace* const place = placeIn(o_memory, i_field);
  if (place == nullptr) {
    return std::nullopt;
  }
  if (i_suggester != nullptr) {
    if (std::optional<FieldEdit> edit =
            i_suggester->takeEdit(textOf(*place, i_text))) {
      place->cursor = edit->cursor;
      o_memory.regains = false;
      o_memory.returning = FRAMES_TO_RETURN;
      return FieldReturn{std::move(*edit), true};
    }
  }
  if (std::exchange(o_memory.regains, false)) {
    return FieldReturn{{std::string(i_text), place->cursor}, false};
  }
  return std::nullopt;
}

std::optional<ui::TextFieldEdit> FieldDropDown::editOf(
    const std::optional<FieldReturn>& i_back) {
  if (!i_back) {
    return std::nullopt;
  }
  return ui::TextFieldEdit{i_back->edit.text, i_back->edit.cursor};
}

DropOutcome FieldDropDown::draw(const FieldDropSpec& i_spec,
                                const ui::TextFieldResult& i_typed,
                                const ui::Look& i_look,
                                SuggestMemory& o_memory) {
  follow(i_spec, i_typed, o_memory);
  const SuggestPlace* const place = placeIn(o_memory, i_spec.field);
  if (place != nullptr && i_spec.suggester != nullptr) {
    i_spec.suggester->see(textOf(*place, i_spec.text));
  }
  Drawn drawn;
  if (o_memory.open == i_spec.field) {
    drawn = drawList(i_spec, i_typed.entered, i_look, o_memory);
  }
  DropOutcome outcome;
  outcome.picked = std::move(drawn.recent);
  if (i_typed.left && o_memory.open == i_spec.field) {
    o_memory.keyboard = false;
  }
  if (drawn.suggested && place != nullptr) {
    // The field keeps the text until the suggester has a new one, so this is
    // neither Enter nor leaving.
    i_spec.suggester->pick(*drawn.suggested, textOf(*place, i_spec.text));
    close(o_memory);
    giveBack(o_memory);
    return outcome;
  }
  outcome.entered = i_typed.entered;
  // Dear ImGui takes the keyboard from the field at a press of the mouse. That
  // is not leaving it when the press is on the drop-down.
  outcome.left = i_typed.left && !drawn.pressed;
  if (o_memory.open == i_spec.field) {
    if (outcome.picked || outcome.left) {
      close(o_memory);
    } else if (!o_memory.keyboard && o_memory.returning == 0U &&
               !drawn.pressed && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
      // The press ended on no row: on a heading, or after a scroll.
      if (place != nullptr) {
        giveBack(o_memory);
      } else {
        close(o_memory);
      }
    }
  }
  if (place != nullptr && !i_typed.active && o_memory.open != i_spec.field &&
      o_memory.returning == 0U) {
    o_memory.place.reset();
  }
  return outcome;
}

bool FieldDropDown::isSeen(const SuggestMemory& i_memory) {
  return i_memory.place && isQuick(i_memory.place->field);
}

bool FieldDropDown::isReturning(const SuggestMemory& i_memory) {
  return i_memory.place && (i_memory.regains || i_memory.returning > 0U);
}

}  // namespace iv::logcat
