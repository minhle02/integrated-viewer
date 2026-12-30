#include "iv/logcat/app/search/SearchUpdate.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/app/RecentList.h"
#include "iv/logcat/app/rows/RowList.h"
#include "iv/logcat/app/rows/RowListUpdate.h"
#include "iv/logcat/app/search/SearchPattern.h"
#include "iv/mvu/Compose.h"
#include "iv/mvu/Overloaded.h"

namespace iv::logcat {
namespace {

using Outs = std::vector<SearchOut>;

void toResults(const RowListMsg& i_msg, SearchState& o_state, Outs& o_out) {
  for (const RowListOut& out :
       mvu::Compose::child<RowListUpdate>(o_state.results, i_msg)) {
    std::visit(mvu::Overloaded{
                   [&o_out](const RowsWanted& i_wanted) {
                     o_out.emplace_back(SearchRowsWanted{i_wanted});
                   },
                   [&o_out](const RowsCopy& i_copy) {
                     o_out.emplace_back(SearchCopyWanted{i_copy});
                   },
               },
               out);
  }
}

// Forgets the results and how the search went.
void clearFound(SearchState& o_state, Outs& o_out) {
  o_state.rowsCovered = 0U;
  o_state.rowsSearched = 0U;
  o_state.problems.clear();
  toResults(RowsClear{}, o_state, o_out);
  o_out.emplace_back(SearchResultsDropped{});
}

bool isIdle(const SearchState& i_state) {
  return std::holds_alternative<SearchIdle>(i_state.phase);
}

// Whether the engine is still searching.
bool isSearching(const SearchState& i_state) {
  return std::holds_alternative<SearchStarting>(i_state.phase) ||
         std::holds_alternative<SearchRunning>(i_state.phase);
}

// One function for each message. A message without one stops the build.

void on(const SearchEdited& i_msg, SearchState& o_state, Outs& o_out) {
  if (o_state.entered.ignoreCase != i_msg.entered.ignoreCase) {
    o_out.emplace_back(SearchOptionsChanged{});
  }
  o_state.entered = i_msg.entered;
  o_state.refusal.reset();
}

void on(const SearchRegexSet& i_msg, SearchState& o_state, Outs& o_out) {
  if (o_state.regex != i_msg.regex) {
    o_out.emplace_back(SearchOptionsChanged{});
  }
  o_state.regex = i_msg.regex;
  o_state.refusal.reset();
}

// What goes to the engine is a pattern either way: the words of the text, or
// the regular expression as it was typed, which matches exactly.
void on(const SearchPressed&, SearchState& o_state, Outs& o_out) {
  if (o_state.sent || o_state.entered.pattern.empty()) {
    return;
  }
  TextMatch pattern{o_state.regex
                        ? o_state.entered.pattern
                        : SearchPattern::words(o_state.entered.pattern),
                    o_state.entered.ignoreCase};
  o_state.sent = pattern;
  o_state.sentText = o_state.entered.pattern;
  o_state.sentRegex = o_state.regex;
  o_out.emplace_back(SearchSubmitted{std::move(pattern)});
}

void on(const SearchClearPressed&, SearchState& o_state, Outs& o_out) {
  o_state.refusal.reset();
  if (isIdle(o_state)) {
    return;
  }
  o_state.phase = SearchIdle{};
  o_state.active.reset();
  clearFound(o_state, o_out);
  o_out.emplace_back(SearchCancelled{});
}

// A refused search leaves the one before as it was.
void on(const SearchReplied& i_msg, SearchState& o_state, Outs& o_out) {
  if (!o_state.sent) {
    return;
  }
  const TextMatch pattern = std::move(*o_state.sent);
  o_state.sent.reset();
  const std::optional<std::string> text = std::move(o_state.sentText);
  o_state.sentText.reset();
  o_state.refusal = i_msg.error;
  if (!i_msg.error) {
    clearFound(o_state, o_out);
    o_state.pattern = pattern;
    o_state.active =
        ActiveSearch{text.value_or(""), o_state.sentRegex, pattern};
    o_state.phase = SearchStarting{};
    if (o_state.keepsRecent && text &&
        RecentList::pushed(o_state.recent, *text)) {
      o_out.emplace_back(SearchRecentChanged{});
    }
  }
}

void on(const SearchProgressed& i_msg, SearchState& o_state, Outs& o_out) {
  if (!isSearching(o_state)) {
    return;
  }
  o_state.phase = SearchRunning{};
  o_state.rowsCovered = i_msg.rowsCovered;
  o_state.rowsSearched = i_msg.rowsSearched;
  toResults(RowsCounted{i_msg.hitCount}, o_state, o_out);
}

void on(const SearchEnded&, SearchState& o_state, Outs&) {
  if (isSearching(o_state)) {
    o_state.phase = SearchDone{};
  }
}

// Also after the search: reading results can find that a file is gone.
void on(const SearchErrored& i_msg, SearchState& o_state, Outs&) {
  if (isIdle(o_state)) {
    return;
  }
  if (!i_msg.file) {
    o_state.phase = SearchStopped{i_msg.error};
  } else if (!std::ranges::contains(o_state.problems, *i_msg.file,
                                    &FileProblem::file)) {
    o_state.problems.push_back({*i_msg.file, i_msg.error});
  }
}

void on(const SearchReset&, SearchState& o_state, Outs& o_out) {
  o_state.sent.reset();
  o_state.sentText.reset();
  o_state.refusal.reset();
  o_state.phase = SearchIdle{};
  o_state.active.reset();
  clearFound(o_state, o_out);
}

void on(const SearchRestarted&, SearchState& o_state, Outs& o_out) {
  if (isIdle(o_state)) {
    return;
  }
  o_state.phase = SearchStarting{};
  clearFound(o_state, o_out);
}

void on(const SearchRows& i_msg, SearchState& o_state, Outs& o_out) {
  toResults(i_msg.msg, o_state, o_out);
}

void on(const SearchResultPressed& i_msg, const SearchState& i_state,
        Outs& o_out) {
  if (const Row* const row = RowList::at(i_state.results, i_msg.row)) {
    o_out.emplace_back(SearchResultOpened{row->id});
  }
}

}  // namespace

mvu::Step<SearchState, SearchOut> SearchUpdate::apply(SearchState i_state,
                                                      const SearchMsg& i_msg) {
  Outs out;
  std::visit([&i_state, &out](const auto& i_one) { on(i_one, i_state, out); },
             i_msg);
  return {std::move(i_state), std::move(out)};
}

bool SearchUpdate::isShown(const SearchState& i_state) {
  return i_state.sent.has_value() || i_state.refusal.has_value() ||
         !isIdle(i_state);
}

}  // namespace iv::logcat
