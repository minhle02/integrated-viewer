#include "iv/logcat/ui/SearchPanel.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <format>
#include <string>
#include <variant>

#include "iv/logcat/ui/Format.h"
#include "iv/ui/Button.h"
#include "iv/ui/EmptyState.h"
#include "iv/ui/Icons.h"
#include "iv/ui/PaintedText.h"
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

// The width the header keeps for the query at least, and the most it takes.
constexpr float NARROWEST_QUERY = 80.0F;

void header(const SearchState& i_state, LogPainter* const o_painter,
            const ui::Look& i_look,
            const mvu::Dispatch<SearchMsg>& i_dispatch) {
  const bool idle = std::holds_alternative<SearchIdle>(i_state.phase);
  const float right = ImGui::GetCursorScreenPos().x +
                      ImGui::GetContentRegionAvail().x - ui::CONTROL_HEIGHT -
                      ui::SPACING_4;
  ui::SidePanel::header("Search results", i_look, [&] {
    const float top = ImGui::GetCursorScreenPos().y;
    const std::string note = noteOf(i_state);
    // A copy of the query in the colors of a painter, before the note.
    if (o_painter != nullptr && i_state.active) {
      const std::span<const ui::TextPaint> paints = o_painter->query();
      if (!paints.empty()) {
        const float noteWidth = ImGui::CalcTextSize(note.c_str()).x;
        const float room = right - ImGui::GetCursorScreenPos().x - noteWidth -
                           ui::SPACING_8 * 2.0F;
        ui::PaintedText::draw({.id = "query",
                               .text = i_state.active->text,
                               .paints = paints,
                               .width = std::max(NARROWEST_QUERY, room)},
                              i_look);
        ImGui::SameLine(0.0F, ui::SPACING_8);
      }
    }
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
                       const mvu::Dispatch<BookmarksMsg>& i_bookmarks,
                       const mvu::Dispatch<TimeMsg>& i_time) {
  const SearchState& state = i_input.search;
  header(state, i_input.painter, i_look, i_dispatch);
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
  const RowTableResult result =
      RowTable::draw({"results", COLUMNS, Highlighter::patternsOf(state),
                      i_input.bookmarks, true, i_input.painter,
                      PAINT_PANEL_SEARCH, i_input.maxLines, i_input.borders},
                     state.results, i_input.filters.active, i_look, o_memory);

  if (result.report) {
    i_dispatch.send(SearchRows{*result.report});
  }
  if (result.copy) {
    i_dispatch.send(SearchRows{*result.copy});
  }
  if (result.pressed) {
    i_dispatch.send(SearchResultPressed{*result.pressed});
  }
  if (result.bookmark) {
    i_bookmarks.send(BookmarkAdded{*result.bookmark});
  }
  if (result.time) {
    i_time.send(*result.time);
  }
  return result.animating;
}

}  // namespace iv::logcat
