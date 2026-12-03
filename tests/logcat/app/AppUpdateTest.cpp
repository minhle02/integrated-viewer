#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <stdexcept>
#include <variant>
#include <vector>

#include "iv/logcat/app/AppUpdate.h"
#include "iv/mvu/Compose.h"

namespace iv::logcat {
namespace {

std::vector<Cmd> apply(AppState& o_state, const AppMsg& i_msg) {
  return mvu::Compose::child<AppUpdate>(o_state, i_msg);
}

// Chooses one file and opens it.
std::vector<Cmd> open(AppState& o_state) {
  apply(o_state, ToFiles{FilesChosen{{"a.log"}}});
  return apply(o_state, ToFiles{FilesOpenPressed{}});
}

// The request a command posts, or nullptr.
template <class T>
const T* posted(const std::vector<Cmd>& i_cmds) {
  if (i_cmds.size() != 1U) {
    return nullptr;
  }
  const auto* const post = std::get_if<PostRequest>(&i_cmds.front());
  return post == nullptr ? nullptr : std::get_if<T>(&post->request);
}

// The newest progress, failing the test if there is none.
LoadProgress progressOf(const AppState& i_state) {
  if (!i_state.files.progress) {
    throw std::logic_error("no progress");
  }
  return *i_state.files.progress;
}

bool isLoading(const AppState& i_state) {
  return std::holds_alternative<FilesLoading>(i_state.files.phase);
}

TEST_CASE("Browsing becomes a command to choose files") {
  AppState state;
  const auto cmds = apply(state, ToFiles{FilesBrowsePressed{}});
  REQUIRE(cmds.size() == 1U);
  REQUIRE(std::holds_alternative<ChooseFiles>(cmds.front()));
}

TEST_CASE("Opening asks the engine for the files, and counts its load") {
  AppState state;
  const auto cmds = open(state);
  const auto* const request = posted<OpenFiles>(cmds);
  REQUIRE(request != nullptr);
  REQUIRE(request->paths.size() == 1U);
  REQUIRE(state.run == 1U);
  open(state);
  REQUIRE(state.run == 2U);
}

TEST_CASE("What is left of an older load is dropped") {
  AppState state;
  open(state);
  apply(state, EngineEvent{RowCountChanged{1U, 0U}});
  open(state);

  // The first load finishes, before the second has said anything.
  apply(state, EngineEvent{LoadFinished{1U}});
  apply(state, EngineEvent{EngineError{1U, 0U, {base::ERROR_CODE_IO, "old"}}});
  REQUIRE(isLoading(state));
  REQUIRE(state.files.problems.empty());

  apply(state, EngineEvent{LoadFinished{2U}});
  REQUIRE(std::holds_alternative<FilesLoaded>(state.files.phase));
}

TEST_CASE("The engine's news about the load reaches the files") {
  AppState state;
  open(state);
  LoadProgress progress;
  progress.run = 1U;
  progress.lineCount = 12U;
  apply(state, EngineEvent{progress});
  REQUIRE(progressOf(state).lineCount == 12U);
  apply(state, EngineEvent{EngineError{1U, 0U, {base::ERROR_CODE_IO, "bad"}}});
  REQUIRE(state.files.problems.size() == 1U);
}

TEST_CASE("Closing asks the engine to, and drops what was loading") {
  AppState state;
  open(state);
  const auto cmds = apply(state, ToFiles{FilesClosePressed{}});
  REQUIRE(posted<CloseSession>(cmds) != nullptr);
  REQUIRE(state.run == 2U);
  apply(state, EngineEvent{LoadFinished{1U}});
  REQUIRE(std::holds_alternative<FilesClosed>(state.files.phase));
}

// A screen of 40 rows at the top, as the log table reports it.
ToLog screenAtTop() { return {RowsReported{{}, {0U, 40U}, std::nullopt}}; }

TEST_CASE("The log's rows are fetched as the table shows them") {
  AppState state;
  open(state);
  apply(state, EngineEvent{RowCountChanged{1U, 500U}});
  REQUIRE(state.log.rows.rowCount == 500U);

  const auto cmds = apply(state, screenAtTop());
  const auto* const fetch = posted<FetchRows>(cmds);
  REQUIRE(fetch != nullptr);
  REQUIRE(std::get<uint64_t>(fetch->start) == 0U);
  REQUIRE(fetch->count == 40U);

  const RowsReady ready{
      1U, 0U, 500U, std::nullopt, std::vector<Row>(40U), fetch->ticket};
  apply(state, EngineEvent{ready});
  REQUIRE(state.log.rows.held.size() == 40U);
}

TEST_CASE("Opening or closing empties the log, also of rows on their way") {
  AppState state;
  open(state);
  apply(state, EngineEvent{RowCountChanged{1U, 500U}});
  apply(state, screenAtTop());
  open(state);
  REQUIRE(state.log.rows.rowCount == 0U);

  const RowsReady old{1U, 0U, 500U, std::nullopt, std::vector<Row>(40U), 1U};
  apply(state, EngineEvent{old});
  REQUIRE(state.log.rows.held.empty());
  REQUIRE(state.log.rows.rowCount == 0U);

  apply(state, EngineEvent{RowCountChanged{2U, 7U}});
  apply(state, ToFiles{FilesClosePressed{}});
  REQUIRE(state.log.rows.rowCount == 0U);
}

// Adds a filter and presses Apply.
std::vector<Cmd> applyFilter(AppState& o_state) {
  FilterItem item;
  item.filter.kind = FILTER_KIND_NEGATIVE;
  item.filter.when.tag = TextMatch{"B", false};
  apply(o_state, ToFilters{FilterAdded{item}});
  return apply(o_state, ToFilters{FiltersApplyPressed{}});
}

RequestReplied taken(const bool i_startedLoad) {
  return {REQUEST_ORIGIN_FILTERS, i_startedLoad, std::nullopt};
}

TEST_CASE("With nothing open, filters are only given to the engine") {
  AppState state;
  const auto cmds = applyFilter(state);
  REQUIRE(posted<SetFilters>(cmds) != nullptr);
  const auto& post = std::get<PostRequest>(cmds.front());
  REQUIRE(post.origin == REQUEST_ORIGIN_FILTERS);
  REQUIRE(!post.startsLoad);
  apply(state, taken(false));
  REQUIRE(state.run == 0U);
  REQUIRE(state.filters.applied.filters.size() == 1U);
}

TEST_CASE("Filters the engine takes start a load, from when it says so") {
  AppState state;
  open(state);
  apply(state, EngineEvent{RowCountChanged{1U, 500U}});
  const auto cmds = applyFilter(state);
  REQUIRE(std::get<PostRequest>(cmds.front()).startsLoad);
  // The load there is goes on until the answer.
  apply(state, EngineEvent{LoadFinished{1U}});
  REQUIRE(std::holds_alternative<FilesLoaded>(state.files.phase));

  apply(state, taken(true));
  REQUIRE(state.run == 2U);
  REQUIRE(isLoading(state));
  apply(state, EngineEvent{RowCountChanged{1U, 999U}});  // of the old load
  REQUIRE(state.log.rows.rowCount == 0U);
}

TEST_CASE("Refused filters change nothing but what is said about them") {
  AppState state;
  open(state);
  apply(state, EngineEvent{RowCountChanged{1U, 500U}});
  apply(state, EngineEvent{LoadFinished{1U}});
  applyFilter(state);
  apply(state,
        RequestReplied{REQUEST_ORIGIN_FILTERS, false, RequestError{1U, {}}});
  REQUIRE(state.run == 1U);
  REQUIRE(std::holds_alternative<FilesLoaded>(state.files.phase));
  REQUIRE(state.log.rows.rowCount == 500U);
  REQUIRE(std::holds_alternative<FiltersRejected>(state.filters.phase));
}

TEST_CASE("A message that does not fit does nothing") {
  AppState state;
  REQUIRE(apply(state, ToFiles{FilesOpenPressed{}}).empty());
  REQUIRE(apply(state, ToFiles{FilesClosePressed{}}).empty());
  REQUIRE(state.run == 0U);
}

}  // namespace
}  // namespace iv::logcat
