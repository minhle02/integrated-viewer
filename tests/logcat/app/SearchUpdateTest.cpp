#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/app/search/SearchPattern.h"
#include "iv/logcat/app/search/SearchUpdate.h"
#include "iv/mvu/Compose.h"
#include "support/Required.h"

namespace iv::logcat {
namespace {

std::vector<SearchOut> apply(SearchState& o_state, const SearchMsg& i_msg) {
  return mvu::Compose::child<SearchUpdate>(o_state, i_msg);
}

// The only thing asked for, or nullptr.
template <class T>
const T* only(const std::vector<SearchOut>& i_out) {
  return i_out.size() == 1U ? std::get_if<T>(&i_out.front()) : nullptr;
}

// Whether something of a kind is among what is asked.
template <class T>
bool asksFor(const std::vector<SearchOut>& i_out) {
  return std::ranges::any_of(i_out, [](const SearchOut& i_one) {
    return std::holds_alternative<T>(i_one);
  });
}

template <class Phase>
bool is(const SearchState& i_state) {
  return std::holds_alternative<Phase>(i_state.phase);
}

SearchEdited typed(const char* i_pattern) { return {{i_pattern, true}}; }

// A search the engine has taken.
SearchState taken(const char* i_pattern = "boom") {
  SearchState state;
  apply(state, typed(i_pattern));
  apply(state, SearchPressed{});
  apply(state, SearchReplied{});
  return state;
}

// The table of results shows a screen from the top.
SearchRows resultsOnScreen() {
  return {RowsReported{{}, {0U, 10U}, std::nullopt}};
}

// A taken search with five hits, all held.
SearchState withResults() {
  SearchState state = taken();
  apply(state, SearchProgressed{100U, 100U, 5U});
  apply(state, resultsOnScreen());
  std::vector<Row> rows(5U);
  for (uint32_t index = 0U; index < 5U; ++index) {
    rows[index].id = {0U, 10U + index};
  }
  apply(state, SearchRows{RowsArrived{state.results.lastTicket, 0U, 5U, rows}});
  return state;
}

TEST_CASE("Typing starts nothing, and Enter submits the pattern once") {
  SearchState state;
  REQUIRE(apply(state, SearchPressed{}).empty());
  REQUIRE(apply(state, typed("boom")).empty());
  const auto out = apply(state, SearchPressed{});
  const auto* const submitted = only<SearchSubmitted>(out);
  REQUIRE(submitted != nullptr);
  REQUIRE(submitted->pattern.pattern == "boom");
  REQUIRE(is<SearchIdle>(state));
  REQUIRE(apply(state, SearchPressed{}).empty());
  apply(state, SearchReplied{});
  REQUIRE(is<SearchStarting>(state));
  REQUIRE(state.pattern.pattern == "boom");
}

TEST_CASE("A refused search says why, and leaves the one before") {
  SearchState state = withResults();
  apply(state, typed("("));
  apply(state, SearchPressed{});
  apply(state, SearchReplied{RequestError{
                   std::nullopt, {base::ERROR_CODE_INVALID_ARGUMENT, "bad"}}});
  REQUIRE(state.refusal.has_value());
  REQUIRE(state.results.rowCount == 5U);
  REQUIRE(state.pattern.pattern == "boom");
  apply(state, typed("(a)"));
  REQUIRE(!state.refusal.has_value());
}

TEST_CASE("A search is shown from Enter until it is cleared") {
  SearchState state;
  REQUIRE_FALSE(SearchUpdate::isShown(state));
  apply(state, typed("boom"));
  REQUIRE_FALSE(SearchUpdate::isShown(state));
  apply(state, SearchPressed{});
  REQUIRE(SearchUpdate::isShown(state));  // before the engine replies
  apply(state, SearchReplied{});
  REQUIRE(SearchUpdate::isShown(state));
  apply(state, SearchProgressed{100U, 10U, 3U});
  REQUIRE(SearchUpdate::isShown(state));
  apply(state, SearchEnded{});
  REQUIRE(SearchUpdate::isShown(state));
  apply(state, SearchClearPressed{});
  REQUIRE_FALSE(SearchUpdate::isShown(state));
  // The field keeps its text.
  REQUIRE(state.entered.pattern == "boom");
}

TEST_CASE("A search that stopped with an error is shown") {
  SearchState state = taken();
  apply(state, SearchErrored{std::nullopt, {base::ERROR_CODE_UNKNOWN, "no"}});
  REQUIRE(SearchUpdate::isShown(state));
}

TEST_CASE("A refused search is shown until the field changes") {
  SearchState state;
  apply(state, typed("("));
  apply(state, SearchPressed{});
  apply(state, SearchReplied{RequestError{
                   std::nullopt, {base::ERROR_CODE_INVALID_ARGUMENT, "bad"}}});
  REQUIRE(is<SearchIdle>(state));
  REQUIRE(SearchUpdate::isShown(state));
  apply(state, typed("(a)"));
  REQUIRE_FALSE(SearchUpdate::isShown(state));

  apply(state, SearchPressed{});
  apply(state, SearchReplied{RequestError{}});
  REQUIRE(SearchUpdate::isShown(state));
  apply(state, SearchRegexSet{true});
  REQUIRE_FALSE(SearchUpdate::isShown(state));
}

TEST_CASE("A refused search leaves the one before shown") {
  SearchState state = withResults();
  apply(state, typed("("));
  apply(state, SearchPressed{});
  apply(state, SearchReplied{RequestError{}});
  apply(state, typed("(a)"));
  REQUIRE(SearchUpdate::isShown(state));
}

TEST_CASE("A new search starts with no results") {
  SearchState state = withResults();
  apply(state, typed("bang"));
  apply(state, SearchPressed{});
  apply(state, SearchReplied{});
  REQUIRE(state.results.rowCount == 0U);
  REQUIRE(state.results.held.empty());
  REQUIRE(state.rowsCovered == 0U);
}

TEST_CASE("Progress counts the results, which are fetched as they are seen") {
  SearchState state = taken();
  apply(state, SearchProgressed{100U, 10U, 3U});
  REQUIRE(is<SearchRunning>(state));
  REQUIRE(state.rowsCovered == 100U);
  REQUIRE(state.results.rowCount == 3U);
  const auto out = apply(state, resultsOnScreen());
  const auto* const wanted = only<SearchRowsWanted>(out);
  REQUIRE(wanted != nullptr);
  REQUIRE(wanted->wanted.count == 3U);

  apply(state, SearchProgressed{100U, 100U, 8U});
  apply(state, SearchEnded{});
  REQUIRE(is<SearchDone>(state));
  apply(state, SearchProgressed{100U, 100U, 9U});
  REQUIRE(state.results.rowCount == 8U);
}

TEST_CASE("A file the search cannot read is listed, and an error stops it") {
  SearchState state = taken();
  apply(state, SearchErrored{1U, {base::ERROR_CODE_IO, "gone"}});
  apply(state, SearchErrored{1U, {base::ERROR_CODE_IO, "gone"}});
  REQUIRE(state.problems.size() == 1U);
  apply(state, SearchErrored{std::nullopt, {base::ERROR_CODE_UNKNOWN, "no"}});
  REQUIRE(is<SearchStopped>(state));
}

TEST_CASE("A pressed result opens its line, if the result is held") {
  SearchState state = withResults();
  const auto out = apply(state, SearchResultPressed{2U});
  const auto* const opened = only<SearchResultOpened>(out);
  REQUIRE(opened != nullptr);
  REQUIRE(opened->line.line == 12U);
  REQUIRE(apply(state, SearchResultPressed{99U}).empty());
}

TEST_CASE("Clearing cancels the search, and a reset only forgets it") {
  SearchState state = withResults();
  const auto out = apply(state, SearchClearPressed{});
  REQUIRE(asksFor<SearchCancelled>(out));
  // What was being copied from the results goes with them.
  REQUIRE(asksFor<SearchResultsDropped>(out));
  REQUIRE(is<SearchIdle>(state));
  REQUIRE(state.results.rowCount == 0U);
  REQUIRE(state.entered.pattern == "boom");
  REQUIRE(apply(state, SearchClearPressed{}).empty());

  state = withResults();
  apply(state, SearchPressed{});
  const auto reset = apply(state, SearchReset{});
  REQUIRE(only<SearchResultsDropped>(reset) != nullptr);
  REQUIRE(is<SearchIdle>(state));
  // The answer to what the reset dropped changes nothing.
  apply(state, SearchReplied{});
  REQUIRE(is<SearchIdle>(state));
}

TEST_CASE("A restarted search clears its results and keeps its pattern") {
  SearchState state = withResults();
  apply(state, SearchEnded{});
  REQUIRE(is<SearchDone>(state));

  const auto out = apply(state, SearchRestarted{});

  // As it is after a new search is taken, but the pattern is the same.
  REQUIRE(is<SearchStarting>(state));
  REQUIRE(state.pattern.pattern == "boom");
  REQUIRE(state.entered.pattern == "boom");
  REQUIRE(state.results.rowCount == 0U);
  REQUIRE(state.results.held.empty());
  REQUIRE(state.rowsCovered == 0U);
  REQUIRE(state.rowsSearched == 0U);
  // What was being copied from the results goes with them.
  REQUIRE(asksFor<SearchResultsDropped>(out));
  // The new rows are counted as the engine tells of them.
  apply(state, SearchProgressed{50U, 10U, 2U});
  REQUIRE(is<SearchRunning>(state));
  REQUIRE(state.results.rowCount == 2U);
}

TEST_CASE("A search that is not there is not restarted") {
  SearchState state;
  apply(state, typed("boom"));

  REQUIRE(apply(state, SearchRestarted{}).empty());

  REQUIRE(is<SearchIdle>(state));
  // Nor is one that was cleared, which asks for nothing more.
  state = withResults();
  apply(state, SearchClearPressed{});
  REQUIRE(apply(state, SearchRestarted{}).empty());
  REQUIRE(is<SearchIdle>(state));
}

TEST_CASE("A change of a search button is told, typing is not") {
  SearchState state;
  CHECK(apply(state, SearchEdited{{"a", true}}).empty());
  CHECK(only<SearchOptionsChanged>(apply(state, SearchEdited{{"a", false}})));
  CHECK(only<SearchOptionsChanged>(apply(state, SearchRegexSet{true})));
  CHECK(apply(state, SearchRegexSet{true}).empty());
}

}  // namespace
TEST_CASE("A search is not a regular expression until the user says so") {
  SearchState state;
  REQUIRE(!state.regex);
  apply(state, typed("a.b (c)"));
  const auto out = apply(state, SearchPressed{});
  const auto* const submitted = only<SearchSubmitted>(out);
  REQUIRE(submitted != nullptr);
  // The engine gets the words, and the field is left as typed.
  REQUIRE(submitted->pattern.pattern == SearchPattern::words("a.b (c)"));
  REQUIRE(submitted->pattern.pattern != "a.b (c)");
  REQUIRE(state.entered.pattern == "a.b (c)");
  REQUIRE(testsupport::Required::of(state.sent).pattern ==
          SearchPattern::words("a.b (c)"));
}

TEST_CASE("The results are highlighted by the pattern that was searched") {
  SearchState state;
  apply(state, typed("a.b"));
  apply(state, SearchPressed{});
  apply(state, SearchReplied{});
  REQUIRE(state.pattern.pattern == SearchPattern::words("a.b"));
}

TEST_CASE("A regular expression of words goes as typed, to match exactly") {
  SearchState state;
  apply(state, SearchRegexSet{true});
  apply(state, typed("a b|c@d"));
  const auto out = apply(state, SearchPressed{});
  REQUIRE(only<SearchSubmitted>(out)->pattern.pattern == "a b|c@d");
}

TEST_CASE("As a regular expression, the pattern goes as it was typed") {
  SearchState state;
  apply(state, SearchRegexSet{true});
  REQUIRE(state.regex);
  apply(state, typed("a.b (c)"));
  const auto out = apply(state, SearchPressed{});
  const auto* const submitted = only<SearchSubmitted>(out);
  REQUIRE(submitted != nullptr);
  REQUIRE(submitted->pattern.pattern == "a.b (c)");
  apply(state, SearchReplied{});
  REQUIRE(state.pattern.pattern == "a.b (c)");
}

TEST_CASE("Case is kept with the pattern in both modes") {
  SearchState state;
  apply(state, SearchEdited{{"a.b", true}});
  const auto text = apply(state, SearchPressed{});
  REQUIRE(only<SearchSubmitted>(text)->pattern.ignoreCase);
  apply(state, SearchReplied{});
  apply(state, SearchRegexSet{true});
  const auto regex = apply(state, SearchPressed{});
  REQUIRE(only<SearchSubmitted>(regex)->pattern.ignoreCase);
}

TEST_CASE("Switching the mode searches nothing, and forgets a refusal") {
  SearchState state;
  apply(state, SearchRegexSet{true});
  apply(state, typed("("));
  apply(state, SearchPressed{});
  apply(state, SearchReplied{RequestError{}});
  REQUIRE(state.refusal.has_value());
  const auto out = apply(state, SearchRegexSet{false});
  REQUIRE(only<SearchSubmitted>(out) == nullptr);
  REQUIRE(!state.refusal.has_value());
  REQUIRE(is<SearchIdle>(state));
  // Typed again as text, the same "(" is a plain character.
  const auto again = apply(state, SearchPressed{});
  REQUIRE(only<SearchSubmitted>(again)->pattern.pattern == "\\(");
}

TEST_CASE("The mode stays through a search, and its clearing") {
  SearchState state = taken("a.b");
  apply(state, SearchRegexSet{true});
  apply(state, SearchClearPressed{});
  REQUIRE(state.regex);
}

TEST_CASE("With the recent values off, a taken search is not recorded") {
  SearchState state;
  state.recent = {"one"};
  state.keepsRecent = false;
  apply(state, typed("a.b"));
  apply(state, SearchPressed{});
  CHECK_FALSE(asksFor<SearchRecentChanged>(apply(state, SearchReplied{})));
  CHECK(state.active.has_value());
  CHECK(state.recent == RecentValues{"one"});
}

TEST_CASE("A taken search records the typed text, not the pattern") {
  SearchState state;
  apply(state, typed("a.b"));
  apply(state, SearchPressed{});
  REQUIRE(state.sentText == std::optional<std::string>{"a.b"});
  CHECK(state.recent.empty());
  const auto out = apply(state, SearchReplied{});
  CHECK(asksFor<SearchRecentChanged>(out));
  CHECK(state.recent == RecentValues{"a.b"});
  CHECK_FALSE(state.sentText.has_value());
}

TEST_CASE("A refused search records nothing") {
  SearchState state;
  apply(state, SearchRegexSet{true});
  apply(state, typed("("));
  apply(state, SearchPressed{});
  const auto out = apply(state, SearchReplied{RequestError{}});
  CHECK_FALSE(asksFor<SearchRecentChanged>(out));
  CHECK(state.recent.empty());
  CHECK_FALSE(state.sentText.has_value());
}

TEST_CASE("The same search again moves to the top and gives no copy") {
  SearchState state = taken("one");
  apply(state, typed("two"));
  apply(state, SearchPressed{});
  apply(state, SearchReplied{});
  apply(state, typed("one"));
  apply(state, SearchPressed{});
  apply(state, SearchReplied{});
  CHECK(state.recent == RecentValues{"one", "two"});
}

TEST_CASE("The active search is the one taken, as it was typed") {
  SearchState state;
  apply(state, SearchEdited{{"took (ms)", true}});
  apply(state, SearchRegexSet{true});
  apply(state, SearchPressed{});
  REQUIRE_FALSE(state.active);
  // The mode and the field change while the search waits to be taken.
  apply(state, SearchRegexSet{false});
  apply(state, SearchEdited{{"other", true}});
  apply(state, SearchReplied{});

  REQUIRE(state.active);
  CHECK(state.active->text == "took (ms)");
  CHECK(state.active->regex);
  CHECK(state.active->pattern.pattern == "took (ms)");

  // A refused one leaves it, a clear and a reset forget it.
  apply(state, SearchPressed{});
  apply(state, SearchReplied{RequestError{}});
  CHECK(state.active->text == "took (ms)");
  apply(state, SearchClearPressed{});
  CHECK_FALSE(state.active);
  state = taken();
  apply(state, SearchReset{});
  CHECK_FALSE(state.active);
}

}  // namespace iv::logcat
