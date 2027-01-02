#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/app/AppUpdate.h"
#include "iv/logcat/app/rows/RowList.h"
#include "iv/logcat/app/stream/StreamUpdate.h"
#include "iv/logcat/app/time/TimeUpdate.h"
#include "iv/mvu/Compose.h"
#include "iv/ports/FileRefs.h"
#include "support/Required.h"

namespace iv::logcat {
namespace {

std::vector<Cmd> apply(AppState& o_state, const AppMsg& i_msg) {
  return mvu::Compose::child<AppUpdate>(o_state, i_msg);
}

// Chooses one file and opens it.
std::vector<Cmd> open(AppState& o_state) {
  apply(o_state, ToFiles{FilesChosen{
                     ports::FileRefs::of(ports::VOLUME_ID_FILES, {"a.log"})}});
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

// The log has this many rows, in its first view.
EngineEvent rowsCounted(const uint64_t i_run, const uint64_t i_count,
                        const uint64_t i_view = 0U) {
  return {PanelProgress{i_run, PANEL_LOG, i_view, i_count, 0U, 0U}};
}

// An answer to a fetch of the rows of a panel, in a view of it.
EngineEvent rowsOf(const Panel i_panel, const uint64_t i_view,
                   const uint64_t i_rowCount, std::vector<Row> i_rows,
                   const uint64_t i_ticket) {
  return {RowsReady{1U, i_panel, i_view, 0U, i_rowCount, std::nullopt,
                    std::move(i_rows), i_ticket}};
}

VolumeSpec disk() {
  VolumeSpec spec;
  spec.id = ports::VOLUME_ID_FILES;
  spec.opensFolders = true;
  spec.deletesCaches = true;
  return spec;
}

VolumeSpec captures(const std::string& i_folder) {
  VolumeSpec spec;
  spec.id = ports::VOLUME_ID_CAPTURES;
  spec.root = i_folder;
  spec.save = SAVE_KIND_FILE;
  spec.deletesFiles = true;
  return spec;
}

FolderRef folderAt(const std::string& i_path) {
  return {ports::VOLUME_ID_FILES, i_path};
}

FolderRef captureFolder(const std::string& i_path) {
  return {ports::VOLUME_ID_CAPTURES, i_path};
}

ports::FileRef captured(const std::string& i_path) {
  return {ports::VOLUME_ID_CAPTURES, i_path};
}

TEST_CASE("AppUpdate: a source opens in its order, and closes with its log") {
  const auto files =
      ports::FileRefs::of(ports::VOLUME_ID_HOST, {"z.log", "a.log"});
  AppState state;
  // Files that the user puts in order meanwhile are forgotten.
  apply(state, ToFiles{FilesChosen{
                   ports::FileRefs::of(ports::VOLUME_ID_FILES, {"b.log"})}});
  const auto cmds = apply(state, SourceOpened{7U, 1U, "T-1", files});
  const auto* const request = posted<OpenFiles>(cmds);
  REQUIRE(request != nullptr);
  CHECK(request->files == files);
  CHECK_FALSE(state.files.ordering);
  CHECK(isLoading(state));
  CHECK(state.sourcesOpened == 1U);
  CHECK(testsupport::Required::of(state.source).title == "T-1");

  SECTION("another order of its files is still the source") {
    apply(state, ToFiles{FilesArrangePressed{}});
    apply(state, ToFiles{FilesMoved{0U, FILE_STEP_DOWN}});
    apply(state, ToFiles{FilesOpenPressed{}});
    CHECK(state.files.open.front().path == "a.log");
    CHECK(state.source);
  }
  SECTION("other files are not") {
    open(state);
    CHECK_FALSE(state.source);
    // Its end is of another log now.
    CHECK(apply(state, SourceClosed{1U}).empty());
    CHECK(state.files.open.size() == 1U);
  }
  SECTION("the end of the source closes its log") {
    CHECK(apply(state, SourceClosed{2U}).empty());
    CHECK(posted<CloseSession>(apply(state, SourceClosed{1U})) != nullptr);
    CHECK_FALSE(state.source);
    CHECK(state.files.open.empty());
  }
  SECTION("the user closes it") {
    apply(state, ToFiles{FilesClosePressed{}});
    CHECK_FALSE(state.source);
    CHECK(state.sourcesOpened == 1U);
  }
}

TEST_CASE("AppUpdate: what the tree asks of a source goes to the source") {
  const auto files =
      ports::FileRefs::of(ports::VOLUME_ID_HOST, {"z.log", "a.log"});
  AppState state;
  apply(state, ToExplorer{SourcesListed{{{7U, "T-1", files, true}}}});
  const auto open = apply(state, ToExplorer{SourceOpenPressed{7U}});
  REQUIRE(open.size() == 1U);
  CHECK(std::get<OpenSource>(open.front()).files.files == files);

  apply(state, ToExplorer{SourceFileTicked{{7U, 1U}}});
  const auto save = apply(state, ToExplorer{SaveTickedPressed{}});
  REQUIRE(save.size() == 1U);
  CHECK(std::get<SaveSource>(save.front()).files.source == 7U);
  CHECK(std::get<SaveSource>(save.front()).files.files.size() == 1U);
  // It stays while it saves.
  CHECK(apply(state, ToExplorer{SourceRemovePressed{7U}}).empty());
  apply(state, ToSave{SourceSaveChanged{SourceSaved{}}});
  const auto remove = apply(state, ToExplorer{SourceRemovePressed{7U}});
  REQUIRE(remove.size() == 1U);
  CHECK(std::get<RemoveSource>(remove.front()).source == 7U);
}

TEST_CASE("Browsing becomes a command to choose files") {
  AppState state;
  const auto cmds = apply(state, ToFiles{FilesBrowsePressed{}});
  REQUIRE(cmds.size() == 1U);
  REQUIRE(std::holds_alternative<ChooseFiles>(cmds.front()));
}

TEST_CASE("The explorer's requests become commands for the host") {
  AppState state;
  apply(state, AppStarted{{disk()}});
  const auto choose = apply(state, ToExplorer{FolderPressed{}});
  REQUIRE(choose.size() == 1U);
  REQUIRE(std::holds_alternative<ChooseFolder>(choose.front()));

  const auto list = apply(state, ToExplorer{FolderChosen{"/logs"}});
  REQUIRE(list.size() == 1U);
  const auto* const listed = std::get_if<ListFolder>(&list.front());
  REQUIRE(listed != nullptr);
  REQUIRE(listed->folder == folderAt("/logs"));

  apply(state,
        ToExplorer{FolderListed{
            folderAt("/logs"),
            FolderListing{{{"a.log", false, 1U}, {".iv_cache", true, 0U}}}}});
  apply(state, ToExplorer{CacheDeletePressed{folderAt("/logs/.iv_cache")}});
  const auto removed = apply(state, ToExplorer{CacheDeleteConfirmed{}});
  REQUIRE(removed.size() == 1U);
  REQUIRE(std::holds_alternative<DeleteFolder>(removed.front()));
}

TEST_CASE("The explorer is told which files are in use") {
  AppState state;
  REQUIRE(state.explorer.busy.empty());
  open(state);  // a.log
  REQUIRE(state.explorer.busy == std::set<std::filesystem::path>{"a.log"});
  // Spelled as the explorer spells paths.
  apply(state, ToFiles{FilesChosen{ports::FileRefs::of(
                   ports::VOLUME_ID_FILES, {"./temp-live-run/b.log"})}});
  apply(state, ToFiles{FilesOpenPressed{}});
  REQUIRE(state.explorer.busy ==
          std::set<std::filesystem::path>{"temp-live-run/b.log"});
  apply(state, ToFiles{FilesClosePressed{}});
  REQUIRE(state.explorer.busy.empty());
}

TEST_CASE("The file of a running stream is in use, and free once it stops") {
  AppState state;
  apply(state, ToStream{StreamBegan{}});
  state.stream.file = {ports::VOLUME_ID_CAPTURES, "temp-live-run/logcat-1.log"};
  // Told with the next message, as for any change.
  apply(state, ToExplorer{ExplorerProblemDismissed{}});
  REQUIRE(state.explorer.busy ==
          std::set<std::filesystem::path>{"temp-live-run/logcat-1.log"});
  REQUIRE(state.explorer.viewed.empty());

  // Stopped: nothing writes to it, so it can be opened and saved. The log still
  // shows it, so it cannot be deleted.
  state.stream.phase = StreamStopped{};
  apply(state, ToExplorer{ExplorerProblemDismissed{}});
  REQUIRE(state.explorer.busy.empty());
  REQUIRE(state.explorer.viewed ==
          std::set<std::filesystem::path>{"temp-live-run/logcat-1.log"});

  // Files take the place of the stream: its file is neither.
  open(state);
  REQUIRE(state.explorer.busy == std::set<std::filesystem::path>{"a.log"});
  REQUIRE(state.explorer.viewed.empty());
}

TEST_CASE("Deleting the capture the log shows closes the log first") {
  AppState state;
  apply(state, ToStream{StreamBegan{}});
  state.stream.file = {ports::VOLUME_ID_CAPTURES, "temp-live-run/logcat-1.log"};
  state.stream.phase = StreamStopped{};
  apply(state, ToExplorer{ExplorerStarted{{captures("temp-live-run")}}});
  apply(state, ToExplorer{FolderToggled{captureFolder("temp-live-run")}});
  apply(state,
        ToExplorer{FolderListed{captureFolder("temp-live-run"),
                                FolderListing{{{"logcat-1.log", false, 5U},
                                               {"logcat-0.log", false, 5U}}}}});
  REQUIRE(state.explorer.viewed.size() == 1U);

  // A capture that is not shown is deleted as it is: no log is closed.
  apply(state, ToExplorer{FileTicked{captured("temp-live-run/logcat-0.log")}});
  apply(state, ToExplorer{DeletePressed{}});
  const auto plain = apply(state, ToExplorer{CapturesDeleteConfirmed{}});
  REQUIRE(plain.size() == 1U);
  REQUIRE(std::holds_alternative<DeleteFiles>(plain.front()));
  REQUIRE(StreamUpdate::isShown(state.stream));
  apply(state, ToExplorer{CapturesDeleted{
                   {{"temp-live-run/logcat-0.log"}, 0U, std::nullopt}}});
  // The folder is listed again, with one capture less.
  apply(state,
        ToExplorer{FolderListed{captureFolder("temp-live-run"),
                                FolderListing{{{"logcat-1.log", false, 5U}}}}});

  // The one shown: the engine is told to close, then the host to delete.
  apply(state, ToExplorer{FileTicked{captured("temp-live-run/logcat-1.log")}});
  apply(state, ToExplorer{DeletePressed{}});
  const auto shown = apply(state, ToExplorer{CapturesDeleteConfirmed{}});
  REQUIRE(shown.size() == 2U);
  const auto* const close = posted<CloseSession>({shown.front()});
  REQUIRE(close != nullptr);
  REQUIRE(std::holds_alternative<DeleteFiles>(shown.back()));
  REQUIRE_FALSE(StreamUpdate::isShown(state.stream));
  REQUIRE(state.explorer.viewed.empty());
}

TEST_CASE("Deleting captures becomes a command for the host") {
  AppState state;
  apply(state, ToExplorer{ExplorerStarted{{captures("t")}}});
  apply(state, ToExplorer{FolderToggled{captureFolder("t")}});
  apply(state, ToExplorer{FolderListed{captureFolder("t"),
                                       FolderListing{{{"c.log", false, 5U}}}}});
  apply(state, ToExplorer{FileTicked{captured("t/c.log")}});
  apply(state, ToExplorer{DeletePressed{}});
  const auto cmds = apply(state, ToExplorer{CapturesDeleteConfirmed{}});
  REQUIRE(cmds.size() == 1U);
  const auto* const wanted = std::get_if<DeleteFiles>(&cmds.front());
  REQUIRE(wanted != nullptr);
  REQUIRE(wanted->files.paths == std::vector<std::filesystem::path>{"t/c.log"});
}

TEST_CASE("Saving the ticked files asks where, then has the host write them") {
  AppState state;
  apply(state, AppStarted{{captures("/cap")}});
  apply(state, ToExplorer{FolderToggled{captureFolder("/cap")}});
  apply(state, ToExplorer{FolderListed{captureFolder("/cap"),
                                       FolderListing{{{"b.log", false, 1U},
                                                      {"a.log", false, 1U}}}}});
  apply(state, ToExplorer{FolderTicked{captureFolder("/cap")}});
  const auto ask = apply(state, ToExplorer{SaveTickedPressed{}});
  REQUIRE(ask.size() == 1U);
  const auto* const choose = std::get_if<ChooseSaveFile>(&ask.front());
  REQUIRE(choose != nullptr);
  REQUIRE(choose->suggestedName == "combined.log");

  const auto write = apply(
      state, ToSave{SaveDestinationChosen{std::filesystem::path("/o/x")}});
  REQUIRE(write.size() == 1U);
  const auto* const save = std::get_if<SaveFiles>(&write.front());
  REQUIRE(save != nullptr);
  REQUIRE(save->destination == std::filesystem::path("/o/x"));
  REQUIRE(save->sources.volume == ports::VOLUME_ID_CAPTURES);
  REQUIRE(save->sources.paths ==
          std::vector<std::filesystem::path>{"/cap/a.log", "/cap/b.log"});

  apply(state, ToSave{SaveFinished{42U}});
  REQUIRE(std::holds_alternative<SaveSaved>(state.save.phase));
  // Other logs, other note.
  open(state);
  REQUIRE(std::holds_alternative<SaveIdle>(state.save.phase));
}

TEST_CASE("The file of a stream is saved as one, under its own name") {
  AppState state;
  apply(state, AppStarted{{captures("temp-live-run")}});
  apply(state, ToStream{StreamBegan{}});
  state.stream.file = {ports::VOLUME_ID_CAPTURES, "temp-live-run/logcat-9.log"};
  const auto ask =
      apply(state, ToSave{SavePressed{
                       {ports::VOLUME_ID_CAPTURES, {state.stream.file.path}}}});
  REQUIRE(ask.size() == 1U);
  const auto* const choose = std::get_if<ChooseSaveFile>(&ask.front());
  REQUIRE(choose != nullptr);
  REQUIRE(choose->suggestedName == "logcat-9.log");
}

TEST_CASE("Files ticked in the explorer go to be put in order") {
  AppState state;
  apply(state, AppStarted{{disk()}});
  apply(state, ToExplorer{FolderChosen{"/logs"}});
  apply(state, ToExplorer{FolderListed{folderAt("/logs"),
                                       FolderListing{{{"b.log", false, 1U},
                                                      {"a.log", false, 1U}}}}});
  apply(state, ToExplorer{FolderTicked{folderAt("/logs")}});
  apply(state, ToExplorer{OpenPressed{}});
  REQUIRE(state.files.ordering.has_value());
  REQUIRE(testsupport::Required::of(state.files.ordering).size() == 2U);
  REQUIRE(testsupport::Required::of(state.files.ordering).front().path ==
          std::filesystem::path("/logs/a.log"));
  REQUIRE(state.explorer.ticked.empty());
}

TEST_CASE("Opening asks the engine for the files, and counts its load") {
  AppState state;
  const auto cmds = open(state);
  const auto* const request = posted<OpenFiles>(cmds);
  REQUIRE(request != nullptr);
  REQUIRE(request->files.size() == 1U);
  REQUIRE(state.run == 1U);
  open(state);
  REQUIRE(state.run == 2U);
}

TEST_CASE("What is left of an older load is dropped") {
  AppState state;
  open(state);
  apply(state, rowsCounted(1U, 0U));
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
  apply(state, rowsCounted(1U, 500U));
  REQUIRE(state.log.rows.rowCount == 500U);

  const auto cmds = apply(state, screenAtTop());
  const auto* const fetch = posted<FetchRows>(cmds);
  REQUIRE(fetch != nullptr);
  REQUIRE(std::get<uint64_t>(fetch->start) == 0U);
  REQUIRE(fetch->count == 40U);

  apply(state,
        rowsOf(PANEL_LOG, 0U, 500U, std::vector<Row>(40U), fetch->ticket));
  REQUIRE(state.log.rows.held.size() == 40U);
}

TEST_CASE("Opening or closing empties the log, also of rows on their way") {
  AppState state;
  open(state);
  apply(state, rowsCounted(1U, 500U));
  apply(state, screenAtTop());
  open(state);
  REQUIRE(state.log.rows.rowCount == 0U);

  apply(state, rowsOf(PANEL_LOG, 0U, 500U, std::vector<Row>(40U), 1U));
  REQUIRE(state.log.rows.held.empty());
  REQUIRE(state.log.rows.rowCount == 0U);

  apply(state, rowsCounted(2U, 7U));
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

RequestReplied taken() { return {REQUEST_ORIGIN_FILTERS, std::nullopt}; }

TEST_CASE("With nothing open, filters are only given to the engine") {
  AppState state;
  const auto cmds = applyFilter(state);
  const auto* const layer = posted<SetLayer>(cmds);
  REQUIRE(layer != nullptr);
  REQUIRE(layer->layer == LAYER_FILTERS);
  REQUIRE(layer->extent == LAYER_EXTENT_ALL);
  REQUIRE(layer->filters.size() == 1U);
  const auto& post = std::get<PostRequest>(cmds.front());
  REQUIRE(post.origin == REQUEST_ORIGIN_FILTERS);
  apply(state, taken());
  REQUIRE(state.run == 0U);
  REQUIRE(state.filters.applied.filters.size() == 1U);
  // The engine says when its log is built, with nothing open too.
  REQUIRE(state.log.building.has_value());
  apply(state, EngineEvent{PanelFinished{0U, PANEL_LOG, 1U}});
  REQUIRE(!state.log.building.has_value());
}

TEST_CASE("Filters the engine takes start no load, but a new view of the log") {
  AppState state;
  open(state);
  apply(state, rowsCounted(1U, 500U));
  const auto cmds = applyFilter(state);
  REQUIRE(posted<SetLayer>(cmds) != nullptr);
  // The load there is goes on, and the views stay until the answer.
  apply(state, EngineEvent{LoadFinished{1U}});
  REQUIRE(std::holds_alternative<FilesLoaded>(state.files.phase));
  REQUIRE(state.views[PANEL_LOG] == 0U);

  const auto reply = apply(state, taken());
  REQUIRE(state.run == 1U);
  REQUIRE(std::holds_alternative<FilesLoaded>(state.files.phase));
  REQUIRE(state.views[PANEL_LOG] == 1U);
  REQUIRE(state.views[PANEL_SEARCH] == 1U);
  // The log is built again, from where the user was: nothing is held.
  REQUIRE(state.log.rows.rowCount == 0U);
  REQUIRE(state.log.building.has_value());
  REQUIRE(reply.empty());
  apply(state, rowsCounted(1U, 999U));  // of the first view: left over
  REQUIRE(state.log.rows.rowCount == 0U);
}

TEST_CASE("The log is built again as the engine says, and then it is done") {
  AppState state;
  open(state);
  apply(state, rowsCounted(1U, 500U));
  applyFilter(state);
  apply(state, taken());

  apply(state, EngineEvent{PanelProgress{1U, PANEL_LOG, 1U, 40U, 30U, 120U}});
  REQUIRE(state.log.rows.rowCount == 40U);
  REQUIRE(state.log.building.has_value());
  REQUIRE(state.log.building.value_or(LogBuilding{}).linesChecked == 30U);
  REQUIRE(state.log.building.value_or(LogBuilding{}).linesToCheck == 120U);
  // A finished panel of the view before it says nothing.
  apply(state, EngineEvent{PanelFinished{1U, PANEL_LOG, 0U}});
  REQUIRE(state.log.building.has_value());

  apply(state, EngineEvent{PanelFinished{1U, PANEL_LOG, 1U}});
  REQUIRE(!state.log.building.has_value());
  // Later progress, as of a stream, goes on counting, and is not building.
  apply(state, EngineEvent{PanelProgress{1U, PANEL_LOG, 1U, 45U, 40U, 160U}});
  REQUIRE(state.log.rows.rowCount == 45U);
  REQUIRE(!state.log.building.has_value());
}

std::vector<Cmd> search(AppState& o_state);

TEST_CASE("A layer is sent for each kind of change, and counts its panels") {
  AppState state;
  open(state);

  // The list: both panels are above layer 1.
  applyFilter(state);
  apply(state, taken());
  REQUIRE(state.views[PANEL_LOG] == 1U);
  REQUIRE(state.views[PANEL_SEARCH] == 1U);

  // The quick filter, which a level button sends as it is pressed.
  const auto level = apply(state, ToFilters{LevelToggled{LOG_LEVEL_ERROR}});
  const auto* const quick = posted<SetLayer>(level);
  REQUIRE(quick != nullptr);
  REQUIRE(quick->layer == LAYER_QUICK);
  REQUIRE(quick->filters.size() == 1U);
  REQUIRE(quick->filters.front().when.levels == 1U << LOG_LEVEL_ERROR);
  REQUIRE(quick->filters.front().kind == FILTER_KIND_POSITIVE);
  apply(state, taken());
  REQUIRE(state.views[PANEL_LOG] == 2U);
  REQUIRE(state.views[PANEL_SEARCH] == 2U);

  // The search is the top of its panel alone.
  search(state);
  REQUIRE(state.views[PANEL_LOG] == 2U);
  REQUIRE(state.views[PANEL_SEARCH] == 3U);
}

TEST_CASE("Refused filters change nothing but what is said about them") {
  AppState state;
  open(state);
  apply(state, rowsCounted(1U, 500U));
  apply(state, EngineEvent{LoadFinished{1U}});
  applyFilter(state);
  apply(state, RequestReplied{REQUEST_ORIGIN_FILTERS, RequestError{1U, {}}});
  REQUIRE(state.run == 1U);
  REQUIRE(std::holds_alternative<FilesLoaded>(state.files.phase));
  REQUIRE(state.log.rows.rowCount == 500U);
  REQUIRE(state.views[PANEL_LOG] == 0U);
  REQUIRE(!state.log.building.has_value());
  REQUIRE(std::holds_alternative<FiltersRejected>(state.filters.phase));
}

// Searches for a pattern, and answers that the engine took it.
std::vector<Cmd> search(AppState& o_state) {
  apply(o_state, ToSearch{SearchEdited{{"boom", false}}});
  const auto cmds = apply(o_state, ToSearch{SearchPressed{}});
  apply(o_state, RequestReplied{REQUEST_ORIGIN_SEARCH, std::nullopt});
  return cmds;
}

// The search of a view of the search panel has this many hits.
EngineEvent hits(const uint64_t i_run, const uint64_t i_view,
                 const uint64_t i_count) {
  return {PanelProgress{i_run, PANEL_SEARCH, i_view, i_count, 10U, 10U}};
}

// The app asks for the days, and the engine has these. What the app posts then.
std::vector<Cmd> tellDays(AppState& o_state, std::vector<std::string> i_days) {
  return apply(o_state, EngineEvent{DaysListed{o_state.run, o_state.time.ticket,
                                               std::move(i_days)}});
}

TEST_CASE("Limits that the engine takes start each panel again") {
  AppState state;
  open(state);
  const auto asked = apply(
      state, ToTime{TimeLinePicked{TIME_SIDE_FROM, "11-20", "14:05:00.000"}});
  REQUIRE(posted<ListDays>(asked) != nullptr);
  const auto cmds = tellDays(state, {"11-20"});
  const auto* const layer = posted<SetLayer>(cmds);
  REQUIRE(layer != nullptr);
  CHECK(layer->layer == LAYER_TIME);
  CHECK(layer->extent == LAYER_EXTENT_ALL);

  const auto views = state.views;
  apply(state, RequestReplied{REQUEST_ORIGIN_TIME, std::nullopt});
  CHECK(TimeUpdate::isOn(state.time));
  CHECK(state.views[PANEL_LOG] == views[PANEL_LOG] + 1U);
  CHECK(state.views[PANEL_SEARCH] == views[PANEL_SEARCH] + 1U);
  CHECK(state.log.building.has_value());

  // Other files: the engine drops the limits, and the app does too. An answer
  // that comes late counts no view.
  open(state);
  CHECK_FALSE(TimeUpdate::isOn(state.time));
  apply(state, RequestReplied{REQUEST_ORIGIN_TIME, std::nullopt});
  CHECK(state.views[PANEL_LOG] == 0U);
}

TEST_CASE("An engine without the time filter does not stop the load") {
  AppState state;
  open(state);
  const base::Error unknown{base::ERROR_CODE_INVALID_ARGUMENT,
                            "not a message: a request of a kind"};
  apply(state, ToTime{TimePanelOpened{}});
  apply(state, EngineEvent{EngineError{state.run, std::nullopt, unknown}});
  CHECK(state.time.isTooOld);
  CHECK(isLoading(state));

  // It is not asked again, also with other files.
  open(state);
  CHECK(apply(state, ToTime{TimePanelOpened{}}).empty());
  // The same error with no question is one of the load.
  apply(state, EngineEvent{EngineError{state.run, std::nullopt, unknown}});
  CHECK_FALSE(isLoading(state));
}

TEST_CASE("A search is asked of the engine, and its news followed") {
  AppState state;
  open(state);
  const auto cmds = search(state);
  const auto* const layer = posted<SetLayer>(cmds);
  REQUIRE(layer != nullptr);
  REQUIRE(layer->layer == LAYER_SEARCH);
  // It covers what the log has when the engine takes it.
  REQUIRE(layer->extent == LAYER_EXTENT_SHOWN);
  REQUIRE(layer->filters.size() == 1U);
  REQUIRE(layer->filters.front().when.line.has_value());
  REQUIRE(layer->filters.front().when.line.value_or(TextMatch{}).pattern ==
          "boom");
  REQUIRE(state.views[PANEL_SEARCH] == 1U);
  REQUIRE(state.views[PANEL_LOG] == 0U);
  apply(state, hits(1U, 1U, 2U));
  REQUIRE(state.search.results.rowCount == 2U);
  apply(state, EngineEvent{PanelFinished{1U, PANEL_SEARCH, 1U}});
  REQUIRE(std::holds_alternative<SearchDone>(state.search.phase));
}

TEST_CASE("What is left of an older search is dropped") {
  AppState state;
  open(state);
  search(state);
  search(state);
  apply(state, hits(1U, 1U, 7U));  // of the first, still on its way
  REQUIRE(state.search.results.rowCount == 0U);
  apply(state, hits(1U, 2U, 3U));
  REQUIRE(state.search.results.rowCount == 3U);

  // Clearing is the empty layer, taken at once, and makes a view of its own.
  const auto cmds = apply(state, ToSearch{SearchClearPressed{}});
  const auto* const layer = posted<SetLayer>(cmds);
  REQUIRE(layer != nullptr);
  REQUIRE(layer->layer == LAYER_SEARCH);
  REQUIRE(layer->filters.empty());
  REQUIRE(state.views[PANEL_SEARCH] == 3U);
}

TEST_CASE("New filters search again, and other files drop the search") {
  AppState state;
  open(state);
  search(state);
  apply(state, hits(1U, 1U, 2U));
  REQUIRE(state.search.results.rowCount == 2U);
  applyFilter(state);
  const auto cmds = apply(state, taken());

  // The results are gone for now, and the pattern is still there.
  REQUIRE(cmds.empty());  // the engine redoes the search by itself
  REQUIRE(std::holds_alternative<SearchStarting>(state.search.phase));
  REQUIRE(state.search.pattern.pattern == "boom");
  REQUIRE(state.search.results.rowCount == 0U);
  REQUIRE(state.views[PANEL_SEARCH] == 2U);
  apply(state, hits(1U, 1U, 5U));  // of the view before: left over
  REQUIRE(state.search.results.rowCount == 0U);
  apply(state, hits(1U, 2U, 3U));
  REQUIRE(state.search.results.rowCount == 3U);

  open(state);
  REQUIRE(std::holds_alternative<SearchIdle>(state.search.phase));
  REQUIRE(state.views[PANEL_SEARCH] == 0U);
  REQUIRE(state.views[PANEL_LOG] == 0U);
}

TEST_CASE("Filters taken with no search leave none") {
  AppState state;
  open(state);
  applyFilter(state);
  apply(state, taken());
  REQUIRE(std::holds_alternative<SearchIdle>(state.search.phase));
}

TEST_CASE("Events of a panel go where they belong, in the view it has") {
  AppState state;
  open(state);
  search(state);
  applyFilter(state);
  apply(state, taken());  // views: log 1, search 2

  // The log's events go to the log, the search's to the search.
  apply(state, EngineEvent{PanelProgress{1U, PANEL_SEARCH, 2U, 4U, 1U, 2U}});
  REQUIRE(state.search.results.rowCount == 4U);
  REQUIRE(state.log.rows.rowCount == 0U);
  apply(state, rowsCounted(1U, 50U, 1U));
  REQUIRE(state.log.rows.rowCount == 50U);
  REQUIRE(state.search.results.rowCount == 4U);
  // A view the panel has left is not heard.
  apply(state, rowsCounted(1U, 70U, 0U));
  REQUIRE(state.log.rows.rowCount == 50U);
  // Each panel counts its own: the log's view 1 is the search's view 1 too.
  apply(state, EngineEvent{PanelProgress{1U, PANEL_SEARCH, 1U, 9U, 1U, 2U}});
  REQUIRE(state.search.results.rowCount == 4U);
  // Errors of a panel are about its own rows.
  apply(state, EngineEvent{PanelError{
                   1U, PANEL_SEARCH, 2U, 0U, {base::ERROR_CODE_IO, "gone"}}});
  REQUIRE(state.search.problems.size() == 1U);
  REQUIRE(state.files.problems.empty());
  apply(state, EngineEvent{PanelError{
                   1U, PANEL_LOG, 1U, 0U, {base::ERROR_CODE_IO, "gone"}}});
  REQUIRE(state.files.problems.size() == 1U);
}

TEST_CASE("A newer run starts the views of the panels again") {
  AppState state;
  open(state);
  applyFilter(state);
  apply(state, taken());
  REQUIRE(state.views[PANEL_LOG] == 1U);

  // News of a load the app has not asked for: it counts it.
  apply(state, rowsCounted(2U, 7U, 0U));

  REQUIRE(state.run == 2U);
  REQUIRE(state.views[PANEL_LOG] == 0U);
  REQUIRE(state.log.rows.rowCount == 7U);
}

TEST_CASE("A pressed result has the log look for its line") {
  AppState state;
  open(state);
  apply(state, rowsCounted(1U, 500U));
  search(state);
  apply(state, hits(1U, 1U, 1U));
  const auto fetch =
      apply(state, ToSearch{SearchRows{RowsReported{{}, {0U, 1U}, {}}}});
  const auto* const results = posted<FetchRows>(fetch);
  REQUIRE(results != nullptr);
  REQUIRE(results->panel == PANEL_SEARCH);
  std::vector<Row> rows(1U);
  rows.front().id = {0U, 321U};
  apply(state, rowsOf(PANEL_SEARCH, 1U, 1U, rows, results->ticket));

  const auto cmds = apply(state, ToSearch{SearchResultPressed{0U}});
  const auto* const jump = posted<FetchRows>(cmds);
  REQUIRE(jump != nullptr);
  REQUIRE(std::get<LineId>(jump->start).line == 321U);
}

TEST_CASE("Copying reads what is lacking, and then fills the clipboard") {
  AppState state;
  open(state);
  apply(state, rowsCounted(1U, 500U));
  const auto cmds = apply(state, ToLog{RowsCopyPressed{{{3U, 2U}}}});
  const auto* const fetch = posted<FetchCopy>(cmds);
  REQUIRE(fetch != nullptr);
  REQUIRE(fetch->from == PANEL_LOG);
  REQUIRE(fetch->spans.size() == 1U);

  std::vector<Row> rows(2U);
  // Lines that are not logcat, copied as they are.
  rows[0].line = "c";
  rows[0].message = {0U, 1U};
  rows[1].line = "d";
  rows[1].message = {0U, 1U};
  const auto done =
      apply(state, EngineEvent{CopyReady{1U, fetch->ticket, rows}});
  REQUIRE(done.size() == 1U);
  const auto* const clipboard = std::get_if<SetClipboard>(&done.front());
  REQUIRE(clipboard != nullptr);
  REQUIRE(clipboard->text == "c\nd");
}

TEST_CASE("Opening other files drops a copy being collected") {
  AppState state;
  open(state);
  apply(state, rowsCounted(1U, 500U));
  apply(state, ToLog{RowsCopyPressed{{{3U, 2U}}}});
  open(state);
  REQUIRE(std::holds_alternative<CopyIdle>(state.copy.phase));
}

// A line of the first file that is at level I, to bookmark.
Row infoLine(const uint64_t i_line) {
  Row row;
  row.id = {0U, i_line};
  row.line = "11-29 09:21:04.103  1  2 I Net: up";
  return row;
}

// Whether the only bookmark is greyed out, failing the test if there is none.
bool greyed(const AppState& i_state) {
  if (i_state.bookmarks.items.size() != 1U) {
    throw std::logic_error("not one bookmark");
  }
  return i_state.bookmarks.items.front().hidden;
}

TEST_CASE("Bookmarks are judged by the filters the engine takes") {
  AppState state;
  open(state);
  apply(state, ToBookmarks{BookmarkAdded{infoLine(3U)}});
  REQUIRE(!greyed(state));

  // Only warnings: asked for, and not yet answered.
  apply(state, ToFilters{LevelToggled{LOG_LEVEL_WARNING}});
  REQUIRE(!greyed(state));
  apply(state, RequestReplied{
                   REQUEST_ORIGIN_FILTERS,
                   RequestError{std::nullopt,
                                {base::ERROR_CODE_INVALID_ARGUMENT, "no"}}});
  REQUIRE(!greyed(state));

  apply(state, ToFilters{LevelToggled{LOG_LEVEL_ERROR}});
  apply(state, RequestReplied{REQUEST_ORIGIN_FILTERS, std::nullopt});
  REQUIRE(greyed(state));
}

TEST_CASE("A pressed bookmark has the log look for its line") {
  AppState state;
  open(state);
  apply(state, rowsCounted(1U, 500U));
  apply(state, screenAtTop());
  apply(state, ToBookmarks{BookmarkAdded{infoLine(300U)}});

  const auto cmds = apply(state, ToBookmarks{BookmarkPressed{{0U, 300U}}});
  const auto* const fetch = posted<FetchRows>(cmds);
  REQUIRE(fetch != nullptr);
  REQUIRE(std::get<LineId>(fetch->start).line == 300U);
}

TEST_CASE("Other files, or none, drop the bookmarks") {
  AppState state;
  open(state);
  apply(state, ToBookmarks{BookmarkAdded{infoLine(3U)}});
  open(state);
  REQUIRE(state.bookmarks.items.empty());

  apply(state, ToBookmarks{BookmarkAdded{infoLine(3U)}});
  apply(state, ToFiles{FilesClosePressed{}});
  REQUIRE(state.bookmarks.items.empty());
}

// A color filter on a tag, which is added and applied, as its Apply does.
std::vector<Cmd> addColor(AppState& o_state, const std::string& i_tag) {
  FilterItem item;
  item.filter.kind = FILTER_KIND_COLOR;
  item.filter.when.tag = TextMatch{i_tag, false};
  item.color = ui::UserColor{ui::USER_HUE_YELLOW, ui::USER_SHADE_DARKER};
  const auto added = apply(o_state, ToFilters{FilterAdded{item}});
  const auto pressed = apply(o_state, ToFilters{FiltersApplyPressed{}});
  return added.empty() ? pressed : added;
}

// Holds the first rows of the log, and then of the search results.
void holdLines(AppState& o_state, const std::vector<Row>& i_rows) {
  apply(o_state, rowsCounted(1U, 500U));
  const auto cmds = apply(o_state, screenAtTop());
  const auto* const fetch = posted<FetchRows>(cmds);
  REQUIRE(fetch != nullptr);
  apply(o_state, rowsOf(PANEL_LOG, 0U, 500U, i_rows, fetch->ticket));
}

void holdResults(AppState& o_state, const std::vector<Row>& i_rows) {
  search(o_state);
  apply(o_state, hits(1U, 1U, i_rows.size()));
  const auto cmds =
      apply(o_state, ToSearch{SearchRows{RowsReported{{}, {0U, 40U}, {}}}});
  const auto* const fetch = posted<FetchRows>(cmds);
  REQUIRE(fetch != nullptr);
  apply(o_state,
        rowsOf(PANEL_SEARCH, 1U, i_rows.size(), i_rows, fetch->ticket));
}

// The requests to the engine among the commands: the settings are not them.
std::vector<Cmd> requestsOf(const std::vector<Cmd>& i_cmds) {
  std::vector<Cmd> requests;
  for (const Cmd& cmd : i_cmds) {
    if (std::holds_alternative<PostRequest>(cmd)) {
      requests.push_back(cmd);
    }
  }
  return requests;
}

TEST_CASE("A color filter is never sent to the engine") {
  AppState state;
  open(state);

  REQUIRE(requestsOf(addColor(state, "Net")).empty());
  REQUIRE(
      requestsOf(apply(state, ToFilters{FilterToggled{1U, false}})).empty());
  REQUIRE(requestsOf(apply(state, ToFilters{FilterToggled{1U, true}})).empty());
  REQUIRE(requestsOf(apply(state, ToFilters{FilterRemoved{1U}})).empty());
  REQUIRE(state.run == 1U);
  REQUIRE(state.filters.applied.filters.empty());
}

TEST_CASE("Rows arrive marked by the color filters there are") {
  AppState state;
  open(state);
  addColor(state, "Net");
  addColor(state, "Gps");

  holdLines(state, {infoLine(1U), infoLine(2U)});

  REQUIRE(state.log.rows.marks.size() == 2U);
  REQUIRE(state.log.rows.marks[0] == std::vector<FilterId>{1U});
  REQUIRE(state.log.rows.marks[1] == std::vector<FilterId>{1U});
  REQUIRE(RowList::marksAt(state.log.rows, 1U).size() == 1U);

  holdResults(state, {infoLine(7U)});
  REQUIRE(state.search.results.marks.size() == 1U);
  REQUIRE(state.search.results.marks[0] == std::vector<FilterId>{1U});
}

TEST_CASE("A color edit marks the rows held again, of the log and the search") {
  AppState state;
  open(state);
  holdLines(state, {infoLine(1U), infoLine(2U)});
  holdResults(state, {infoLine(7U)});
  REQUIRE(state.log.rows.marks[0].empty());
  REQUIRE(state.search.results.marks[0].empty());

  // A new color filter.
  REQUIRE(requestsOf(addColor(state, "Net")).empty());
  REQUIRE(state.log.rows.marks[0] == std::vector<FilterId>{1U});
  REQUIRE(state.log.rows.marks[1] == std::vector<FilterId>{1U});
  REQUIRE(state.search.results.marks[0] == std::vector<FilterId>{1U});

  // Edited to look for another tag.
  FilterItem other = state.filters.active.front();
  other.filter.when.tag = TextMatch{"Gps", false};
  REQUIRE(requestsOf(apply(state, ToFilters{FilterChanged{other}})).empty());
  REQUIRE(state.log.rows.marks[0].empty());
  REQUIRE(state.search.results.marks[0].empty());

  // Edited back, and switched off.
  other.filter.when.tag = TextMatch{"Net", false};
  apply(state, ToFilters{FilterChanged{other}});
  REQUIRE(state.log.rows.marks[0] == std::vector<FilterId>{1U});
  apply(state, ToFilters{FilterToggled{1U, false}});
  REQUIRE(state.log.rows.marks[0].empty());
  apply(state, ToFilters{FilterToggled{1U, true}});
  REQUIRE(state.log.rows.marks[1] == std::vector<FilterId>{1U});
  apply(state, ToFilters{FilterRemoved{1U}});
  REQUIRE(state.log.rows.marks[1].empty());
  REQUIRE(state.search.results.marks[0].empty());
}

TEST_CASE("Marks are not made again for a change that does not mark") {
  AppState state;
  open(state);
  addColor(state, "Net");
  holdLines(state, {infoLine(1U)});
  holdResults(state, {infoLine(7U)});
  // Marks no filter made, so that a new making would show.
  state.log.rows.marks[0] = {99U};
  state.search.results.marks[0] = {99U};

  FilterItem negative;
  negative.filter.kind = FILTER_KIND_NEGATIVE;
  negative.filter.when.tag = TextMatch{"B", false};
  apply(state, ToFilters{FilterAdded{negative}});  // 2
  apply(state, ToFilters{FilterMoved{2U, FILTER_STEP_UP}});
  apply(state, ToFilters{FilterToggled{2U, false}});
  apply(state, ToFilters{QuickEdited{std::nullopt, std::nullopt,
                                     TextMatch{"Net", false}, std::nullopt}});
  apply(state, ToFilters{LevelToggled{LOG_LEVEL_ERROR}});
  apply(state, ToFilters{FilterRemoved{2U}});

  REQUIRE(state.log.rows.marks[0] == std::vector<FilterId>{99U});
  REQUIRE(state.search.results.marks[0] == std::vector<FilterId>{99U});

  // A color edit does, and then both are right again.
  FilterItem other = state.filters.active.front();
  other.name = "renamed";
  other.filter.when.tag = TextMatch{"Net", true};
  apply(state, ToFilters{FilterChanged{other}});
  REQUIRE(state.log.rows.marks[0] == std::vector<FilterId>{1U});
}

TEST_CASE("The positive filters the engine takes mark rows from then on") {
  AppState state;
  open(state);
  holdLines(state, {infoLine(1U)});
  FilterItem positive;
  positive.filter.kind = FILTER_KIND_POSITIVE;
  positive.filter.when.tag = TextMatch{"Net", false};
  apply(state, ToFilters{FilterAdded{positive}});
  apply(state, ToFilters{FiltersApplyPressed{}});
  // Asked for, and not yet taken: the engine still has the filters before.
  REQUIRE(state.log.rows.marks[0].empty());
  REQUIRE(state.marking.filters.empty());

  apply(state, taken());
  // The log is built again, so the rows held are no more. Those that come are
  // marked by the filters the engine has taken.
  REQUIRE(state.marking.filters.size() == 1U);
  apply(state,
        rowsOf(PANEL_LOG, 1U, 500U, {infoLine(1U)}, state.log.rows.lastTicket));
  REQUIRE(state.log.rows.marks.size() == 1U);
  REQUIRE(state.log.rows.marks[0] == std::vector<FilterId>{1U});
}

TEST_CASE("A message that does not fit does nothing") {
  AppState state;
  REQUIRE(apply(state, ToFiles{FilesOpenPressed{}}).empty());
  REQUIRE(apply(state, ToFiles{FilesClosePressed{}}).empty());
  REQUIRE(state.run == 0U);
}

// The values that the PutSetting commands keep, in the order of the commands.
std::vector<kvstorage::SettingKey> keptSettings(
    const std::vector<Cmd>& i_cmds) {
  std::vector<kvstorage::SettingKey> keys;
  for (const Cmd& cmd : i_cmds) {
    if (const auto* const put = std::get_if<PutSetting>(&cmd)) {
      keys.push_back(put->setting);
    }
  }
  return keys;
}

TEST_CASE("AppStarted applies a list with a filter that is on") {
  AppState state;
  FilterItem item;
  item.filter.id = 1U;
  item.filter.kind = FILTER_KIND_POSITIVE;
  item.filter.when.tag = TextMatch{"Net", false};
  state.filters.sets.front().items.push_back(item);
  state.filters.active.push_back(item);
  state.filters.lastId = 1U;
  const auto cmds = apply(state, AppStarted{{disk()}});
  bool layerSent = false;
  for (const Cmd& cmd : cmds) {
    if (const auto* const post = std::get_if<PostRequest>(&cmd)) {
      const auto* const layer = std::get_if<SetLayer>(&post->request);
      layerSent =
          layerSent || (layer != nullptr && layer->layer == LAYER_FILTERS);
    }
  }
  CHECK(layerSent);
  // The list is as it was kept: it is not written again.
  CHECK(keptSettings(cmds).empty());
}

TEST_CASE("AppStarted with no filter sends no layer") {
  AppState state;
  const auto cmds = apply(state, AppStarted{{disk()}});
  for (const Cmd& cmd : cmds) {
    CHECK_FALSE(std::holds_alternative<PostRequest>(cmd));
  }
}

TEST_CASE("A change of the filter list gives PutSetting") {
  AppState state;
  FilterItem item;
  item.filter.kind = FILTER_KIND_NEGATIVE;
  item.filter.when.tag = TextMatch{"noise", false};
  const auto cmds = apply(state, ToFilters{FilterAdded{item}});
  const auto keys = keptSettings(cmds);
  REQUIRE(keys.size() == 1U);
  CHECK(keys[0] == kvstorage::SettingKey{"logcat.filters", "set-00000001"});
}

TEST_CASE("A filter list from a newer build is not written") {
  AppState state;
  state.filters.keepList = false;
  FilterItem item;
  item.filter.when.tag = TextMatch{"a", false};
  const auto cmds = apply(state, ToFilters{FilterAdded{item}});
  CHECK(keptSettings(cmds).empty());
  CHECK(state.filters.active.size() == 1U);
}

TEST_CASE("A quick field that the engine took is kept in its recent list") {
  AppState state;
  open(state);
  apply(state, ToFilters{QuickEdited{.pid = std::nullopt,
                                     .tid = std::nullopt,
                                     .tag = TextMatch{"chatty", false},
                                     .message = std::nullopt}});
  const auto sent = apply(state, ToFilters{QuickCommitted{QUICK_FIELD_TAG}});
  REQUIRE(posted<SetLayer>(sent) != nullptr);
  const auto cmds =
      apply(state, RequestReplied{REQUEST_ORIGIN_FILTERS, std::nullopt});
  const auto keys = keptSettings(cmds);
  REQUIRE(keys.size() == 1U);
  CHECK(keys[0] == kvstorage::SettingKey{"logcat.recent", "tag"});
  CHECK(state.filters.recent[QUICK_FIELD_TAG] == RecentValues{"chatty"});
}

TEST_CASE("A search that the engine took is kept in the recent list") {
  AppState state;
  open(state);
  apply(state, ToSearch{SearchEdited{{"timeout", false}}});
  const auto sent = apply(state, ToSearch{SearchPressed{}});
  REQUIRE(posted<SetLayer>(sent) != nullptr);
  const auto cmds =
      apply(state, RequestReplied{REQUEST_ORIGIN_SEARCH, std::nullopt});
  const auto keys = keptSettings(cmds);
  REQUIRE(keys.size() == 1U);
  CHECK(keys[0] == kvstorage::SettingKey{"logcat.recent", "search"});
  CHECK(state.search.recent == RecentValues{"timeout"});
}

TEST_CASE("The lines of a message are set for one view, and kept") {
  const auto [set, cmds] =
      AppUpdate::apply(AppState{}, MaxLinesSet{LOG_VIEW_KIND_WIDGET, 5U});
  CHECK(set.maxLines == MaxLinesOfViews{1U, 5U});
  REQUIRE(cmds.size() == 2U);
  const auto* const put = std::get_if<PutSetting>(&cmds.back());
  REQUIRE(put != nullptr);
  CHECK(put->setting.section == "logcat.view");
  CHECK(put->setting.key == "widgetMaxLines");

  // The same number again writes nothing, and one that does not fit is dropped.
  CHECK(
      AppUpdate::apply(set, MaxLinesSet{LOG_VIEW_KIND_WIDGET, 5U}).out.empty());
  const auto [kept, none] =
      AppUpdate::apply(set, MaxLinesSet{LOG_VIEW_KIND_PAGE, 11U});
  CHECK(kept.maxLines == set.maxLines);
  CHECK(none.empty());
}

TEST_CASE("The table borders are set for every view, and kept") {
  const auto [set, cmds] = AppUpdate::apply(AppState{}, TableBordersSet{true});
  CHECK(set.tableBorders);
  REQUIRE(cmds.size() == 2U);
  const auto* const put = std::get_if<PutSetting>(&cmds.back());
  REQUIRE(put != nullptr);
  CHECK(put->setting == kvstorage::SettingKey{"logcat.view", "tableBorders"});
  CHECK(AppUpdate::apply(set, TableBordersSet{true}).out.empty());
}

TEST_CASE("The recent values turn off for the filters and the search") {
  const auto [set, cmds] = AppUpdate::apply(AppState{}, RecentShownSet{false});
  CHECK_FALSE(set.filters.keepsRecent);
  CHECK_FALSE(set.search.keepsRecent);
  REQUIRE(cmds.size() == 2U);
  const auto* const put = std::get_if<PutSetting>(&cmds.back());
  REQUIRE(put != nullptr);
  CHECK(put->setting == kvstorage::SettingKey{"logcat.view", "recentValues"});
  CHECK(AppUpdate::apply(set, RecentShownSet{false}).out.empty());
}

// The keys of the filter sets that the commands write.
std::vector<std::string> setKeys(const std::vector<Cmd>& i_cmds) {
  std::vector<std::string> keys;
  for (const Cmd& cmd : i_cmds) {
    const auto* const put = std::get_if<PutSetting>(&cmd);
    if (put != nullptr && put->setting.section == "logcat.filters") {
      keys.push_back(put->setting.key);
    }
  }
  return keys;
}

// A state of settings that do not have the filter sets yet.
AppState unwritten() {
  AppState state;
  state.filters.keepList = true;
  state.filters.writeSets = true;
  return state;
}

TEST_CASE("Sets: with no filters to move, a start writes nothing") {
  AppState state = unwritten();
  CHECK(setKeys(apply(state, AppStarted{{disk()}})).empty());
  // The first change writes all sets, the default one too.
  const SetId first = state.filters.sets.front().id;
  const auto cmds = apply(
      state,
      ToFilters{SetsImported{{NamedFilters{.name = "New", .items = {}}}}});
  CHECK(setKeys(cmds).size() == 2U);
  CHECK_FALSE(state.filters.writeSets);
  // Later changes write their own set only.
  CHECK(setKeys(apply(state, ToFilters{SetToggled{first, false}})).size() ==
        1U);
}

TEST_CASE("Sets: filters of older settings move at the start") {
  AppState state = unwritten();
  state.filters.sets.front().items.emplace_back();
  CHECK(setKeys(apply(state, AppStarted{{disk()}})) ==
        std::vector<std::string>{"set-00000001"});
  CHECK_FALSE(state.filters.writeSets);
}

TEST_CASE("The log takes a drop unless a stream or a load is going on") {
  AppState state;
  CHECK(AppUpdate::canDrop(state));  // nothing is open

  SECTION("files") {
    open(state);
    CHECK_FALSE(AppUpdate::canDrop(state));
    SECTION("loaded") { apply(state, ToFiles{FilesFinished{}}); }
    SECTION("failed") {
      apply(state, ToFiles{FilesErrored{
                       std::nullopt, {base::ERROR_CODE_IO, "it is broken"}}});
    }
    CHECK(AppUpdate::canDrop(state));
  }
  SECTION("a stream") {
    state.stream.phase = StreamStarting{};
    CHECK_FALSE(AppUpdate::canDrop(state));
    state.stream.phase = StreamRunning{};
    CHECK_FALSE(AppUpdate::canDrop(state));
    state.stream.phase = StreamStopped{};
    CHECK(AppUpdate::canDrop(state));
  }
}

}  // namespace
}  // namespace iv::logcat
