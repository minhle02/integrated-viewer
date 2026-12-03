#include "iv/logcat/ui/SearchPanel.h"

#include <imgui.h>

#include <array>
#include <format>
#include <string>
#include <variant>

#include "iv/logcat/ui/Format.h"
#include "iv/ui/Button.h"
#include "iv/ui/EmptyState.h"
#include "iv/ui/Icons.h"
#include "iv/ui/Progress.h"
#include "iv/ui/SidePanel.h"
#include "iv/ui/Text.h"

namespace iv::logcat {
namespace {

// How the search is going, in words.
std::string noteOf(const SearchState& i_state) {
  const std::string hits = Format::count(i_state.results.rowCount);
  std::string note;
  if (std::holds_alternative<SearchStarting>(i_state.phase)) {
    note = "Searching\u2026";
  } else if (std::holds_alternative<SearchRunning>(i_state.phase)) {
    note = std::format("{} matches so far, searched {} of {} rows", hits,
                       Format::count(i_state.rowsSearched),
                       Format::count(i_state.rowsCovered));
  } else if (std::holds_alternative<SearchDone>(i_state.phase)) {
    note = std::format("{} matches in {} rows", hits,
                       Format::count(i_state.rowsCovered));
  } else if (const auto* const stopped =
                 std::get_if<SearchStopped>(&i_state.phase)) {
    note = std::format("Search stopped: {}", stopped->error.message);
  }
  if (!i_state.problems.empty()) {
    note += std::format(", {} files could not be read",
                        Format::count(i_state.problems.size()));
  }
  return note;
}

void header(const SearchState& i_state, const ui::Look& i_look,
            const mvu::Dispatch<SearchMsg>& i_dispatch) {
  const bool idle = std::holds_alternative<SearchIdle>(i_state.phase);
  const float right = ImGui::GetCursorScreenPos().x +
                      ImGui::GetContentRegionAvail().x - ui::CONTROL_HEIGHT -
                      ui::SPACING_4;
  ui::SidePanel::header("Search results", i_look, [&] {
    const float top = ImGui::GetCursorScreenPos().y;
    const std::string note = noteOf(i_state);
    ui::Text::draw({.text = note, .kind = ui::TEXT_KIND_DIM}, i_look);
    if (std::holds_alternative<SearchRunning>(i_state.phase) &&
        i_state.rowsCovered > 0U) {
      ImGui::SameLine(0.0F, ui::SPACING_8);
      ui::Progress::draw({.done = static_cast<double>(i_state.rowsSearched) /
                                  static_cast<double>(i_state.rowsCovered),
                          .width = 120.0F},
                         i_look);
    }
    if (!idle) {
      ImGui::SetCursorScreenPos(ImVec2(right, top));
      if (ui::Button::draw({.id = "clear",
                            .icon = ui::ICON_X,
                            .tooltip = "Clear the search"},
                           i_look)) {
        i_dispatch.send(SearchClearPressed{});
      }
    }
  });
}

}  // namespace

bool SearchPanel::draw(const SearchPanelInput& i_input, const ui::Look& i_look,
                       RowTableMemory& o_memory,
                       const mvu::Dispatch<SearchMsg>& i_dispatch,
                       const mvu::Dispatch<BookmarksMsg>& i_bookmarks) {
  const SearchState& state = i_input.search;
  header(state, i_look, i_dispatch);
  if (state.refusal) {
    const std::string refused =
        std::format("Not searched: {}", state.refusal->error.message);
    ui::Text::draw({.text = refused,
                    .kind = ui::TEXT_KIND_ERROR,
                    .wrap = true,
                    .margin = ui::SPACING_8},
                   i_look);
  }
  if (std::holds_alternative<SearchIdle>(state.phase)) {
    ui::EmptyState::draw({.message = "No search yet"}, i_look);
    return false;
  }
  if (state.results.rowCount == 0U) {
    const bool done = std::holds_alternative<SearchDone>(state.phase);
    ui::EmptyState::draw({.message = done ? "No matches" : "Searching\u2026"},
                         i_look);
    return false;
  }

  constexpr std::array<LogColumn, 5> COLUMNS = {
      LOG_COLUMN_LINE, LOG_COLUMN_TIME, LOG_COLUMN_LEVEL, LOG_COLUMN_TAG,
      LOG_COLUMN_MESSAGE};
  const RowTableResult result = RowTable::draw(
      {"results", COLUMNS, {state.pattern, {}, {}, {}, {}}, i_input.bookmarks},
      state.results, i_input.filters.items, i_look, o_memory);

  if (result.report) {
    i_dispatch.send(SearchRows{*result.report});
  }
  if (result.copy) {
    i_dispatch.send(SearchRows{RowsCopyPressed{*result.copy}});
  }
  if (result.pressed) {
    i_dispatch.send(SearchResultPressed{*result.pressed});
  }
  if (result.bookmark) {
    i_bookmarks.send(BookmarkAdded{*result.bookmark});
  }
  return result.animating;
}

}  // namespace iv::logcat
