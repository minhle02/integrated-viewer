#include "iv/logcat/app/AppUpdate.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <format>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/base/PathText.h"
#include "iv/logcat/app/AppSettings.h"
#include "iv/logcat/app/bookmarks/BookmarksUpdate.h"
#include "iv/logcat/app/copy/CopyUpdate.h"
#include "iv/logcat/app/explorer/ExplorerUpdate.h"
#include "iv/logcat/app/files/FilesUpdate.h"
#include "iv/logcat/app/files/ShownFiles.h"
#include "iv/logcat/app/filters/FilterLayers.h"
#include "iv/logcat/app/filters/FiltersUpdate.h"
#include "iv/logcat/app/log/LogUpdate.h"
#include "iv/logcat/app/rows/RowMarks.h"
#include "iv/logcat/app/save/SaveUpdate.h"
#include "iv/logcat/app/search/SearchUpdate.h"
#include "iv/logcat/app/stream/StreamUpdate.h"
#include "iv/logcat/app/time/TimeUpdate.h"
#include "iv/mvu/Compose.h"
#include "iv/mvu/Feature.h"
#include "iv/mvu/Overloaded.h"

namespace iv::logcat {

static_assert(mvu::Feature<BookmarksUpdate>);
static_assert(mvu::Feature<CopyUpdate>);
static_assert(mvu::Feature<ExplorerUpdate>);
static_assert(mvu::Feature<FilesUpdate>);
static_assert(mvu::Feature<FiltersUpdate>);
static_assert(mvu::Feature<LogUpdate>);
static_assert(mvu::Feature<SaveUpdate>);
static_assert(mvu::Feature<SearchUpdate>);
static_assert(mvu::Feature<StreamUpdate>);
static_assert(mvu::Feature<TimeUpdate>);
static_assert(mvu::Feature<AppUpdate>);

namespace {

using Cmds = std::vector<Cmd>;

// Adds the commands to the end.
void append(Cmds& o_cmds, std::vector<Cmd> i_more) {
  std::ranges::move(i_more, std::back_inserter(o_cmds));
}

void toCopy(const CopyMsg& i_msg, AppState& o_state, Cmds& o_cmds) {
  for (const CopyOut& out :
       mvu::Compose::child<CopyUpdate>(o_state.copy, i_msg)) {
    std::visit(mvu::Overloaded{
                   [&o_cmds](const CopyRowsWanted& i_wanted) {
                     o_cmds.emplace_back(PostRequest{i_wanted.fetch});
                   },
                   [&o_cmds](const CopyTextReady& i_ready) {
                     o_cmds.emplace_back(SetClipboard{i_ready.text});
                   },
               },
               out);
  }
}

void startCopy(const Panel i_from, const RowsCopy& i_copy, AppState& o_state,
               Cmds& o_cmds) {
  std::vector<std::string> files;
  if (i_copy.as.field == COPY_FIELD_FILE) {
    for (const ports::FileRef& file :
         ShownFiles::of(o_state.stream, o_state.files)) {
      files.push_back(base::PathText::utf8(file.path.filename()));
    }
  }
  toCopy(CopyStarted{i_from, i_copy.rows, i_copy.missing, i_copy.cut, i_copy.as,
                     std::move(files)},
         o_state, o_cmds);
}

void onLog(const LogOut& i_out, AppState& o_state, Cmds& o_cmds) {
  std::visit(mvu::Overloaded{
                 [&o_cmds](const RowsWanted& i_wanted) {
                   o_cmds.emplace_back(PostRequest{FetchRows{
                       i_wanted.start, i_wanted.count, i_wanted.ticket}});
                 },
                 [&o_state, &o_cmds](const RowsCopy& i_copy) {
                   startCopy(PANEL_LOG, i_copy, o_state, o_cmds);
                 },
             },
             i_out);
}

void toLog(const LogMsg& i_msg, AppState& o_state, Cmds& o_cmds) {
  for (const LogOut& out : mvu::Compose::child<LogUpdate>(o_state.log, i_msg)) {
    onLog(out, o_state, o_cmds);
  }
}

void onSearch(const SearchOut& i_out, AppState& o_state, Cmds& o_cmds) {
  std::visit(
      mvu::Overloaded{
          // It covers the lines the log has: the engine says which they are.
          [&o_cmds](const SearchSubmitted& i_submitted) {
            o_cmds.emplace_back(PostRequest{
                SetLayer{LAYER_SEARCH,
                         FilterLayers::searchLayer(i_submitted.pattern),
                         LAYER_EXTENT_SHOWN},
                REQUEST_ORIGIN_SEARCH});
          },
          // The engine takes an empty layer always, and gives a new view.
          [&o_state, &o_cmds](const SearchCancelled&) {
            ++o_state.views[PANEL_SEARCH];
            o_cmds.emplace_back(
                PostRequest{SetLayer{LAYER_SEARCH, {}, LAYER_EXTENT_ALL}});
          },
          [&o_cmds](const SearchRowsWanted& i_wanted) {
            o_cmds.emplace_back(PostRequest{
                FetchRows{i_wanted.wanted.start, i_wanted.wanted.count,
                          i_wanted.wanted.ticket, PANEL_SEARCH}});
          },
          [&o_state, &o_cmds](const SearchCopyWanted& i_wanted) {
            startCopy(PANEL_SEARCH, i_wanted.copy, o_state, o_cmds);
          },
          // What was being copied from them will not be answered.
          [&o_state, &o_cmds](const SearchResultsDropped&) {
            toCopy(CopyDropped{PANEL_SEARCH}, o_state, o_cmds);
          },
          [&o_state, &o_cmds](const SearchResultOpened& i_opened) {
            toLog(RowsReveal{i_opened.line}, o_state, o_cmds);
          },
          [&o_state, &o_cmds](const SearchOptionsChanged&) {
            append(o_cmds, AppSettings::searchOptions(o_state.search));
          },
          [&o_state, &o_cmds](const SearchRecentChanged&) {
            append(o_cmds, AppSettings::searchRecent(o_state.search));
          },
      },
      i_out);
}

void toSearch(const SearchMsg& i_msg, AppState& o_state, Cmds& o_cmds) {
  for (const SearchOut& out :
       mvu::Compose::child<SearchUpdate>(o_state.search, i_msg)) {
    onSearch(out, o_state, o_cmds);
  }
}

void toBookmarks(const BookmarksMsg& i_msg, AppState& o_state, Cmds& o_cmds) {
  for (const BookmarksOut& out :
       mvu::Compose::child<BookmarksUpdate>(o_state.bookmarks, i_msg)) {
    std::visit(
        [&o_state, &o_cmds](const BookmarkOpened& i_opened) {
          toLog(RowsReveal{i_opened.line}, o_state, o_cmds);
        },
        out);
  }
}

void toTime(const TimeMsg& i_msg, AppState& o_state, Cmds& o_cmds) {
  for (const TimeOut& out :
       mvu::Compose::child<TimeUpdate>(o_state.time, i_msg)) {
    std::visit(
        mvu::Overloaded{
            [&o_cmds](const TimeDaysWanted& i_wanted) {
              o_cmds.emplace_back(PostRequest{ListDays{i_wanted.ticket}});
            },
            [&o_cmds](const TimeSubmitted& i_submitted) {
              o_cmds.emplace_back(PostRequest{
                  SetLayer{LAYER_TIME,
                           FilterLayers::timeLayer(i_submitted.limits),
                           LAYER_EXTENT_ALL},
                  REQUEST_ORIGIN_TIME});
            },
        },
        out);
  }
}

// Saving: asking where, and writing, are the host's.
void toSave(const SaveMsg& i_msg, AppState& o_state, Cmds& o_cmds) {
  for (const SaveOut& out :
       mvu::Compose::child<SaveUpdate>(o_state.save, i_msg)) {
    std::visit(
        mvu::Overloaded{
            [&o_cmds](const SaveChooseWanted& i_wanted) {
              o_cmds.emplace_back(ChooseSaveFile{i_wanted.suggestedName});
            },
            [&o_cmds](const SaveWriteWanted& i_wanted) {
              o_cmds.emplace_back(
                  SaveFiles{i_wanted.files, i_wanted.destination});
            },
            [&o_cmds](const SaveSourceWanted& i_wanted) {
              o_cmds.emplace_back(SaveSource{i_wanted.files});
            },
        },
        out);
  }
}

// A load is on its way: count it, and drop the search and the time filter, as
// the engine does. The views of the panels start again.
void newLoad(AppState& o_state, Cmds& o_cmds) {
  ++o_state.run;
  o_state.forkNote.reset();
  o_state.views = {};
  // What was said of the last save is of other logs now.
  toSave(SaveDismissed{}, o_state, o_cmds);
  o_state.log.building.reset();
  toSearch(SearchReset{}, o_state, o_cmds);
  toTime(TimeReset{}, o_state, o_cmds);
  toCopy(CopyDropped{PANEL_LOG}, o_state, o_cmds);
}

// Applies a message to the stream feature. What it asks of the others is done
// by onStream.
std::vector<StreamOut> updateStream(const StreamMsg& i_msg, AppState& o_state) {
  return mvu::Compose::child<StreamUpdate>(o_state.stream, i_msg);
}

// Forgets the stream shown, and ends it if it runs.
void closeStream(AppState& o_state, Cmds& o_cmds) {
  for (const StreamOut& out : updateStream(StreamClosed{}, o_state)) {
    if (std::holds_alternative<StreamStopWanted>(out)) {
      o_cmds.emplace_back(StopStream{});
    }
  }
}

// Shows nothing: what is open or streamed is closed, and the log is empty.
void closeLog(AppState& o_state, Cmds& o_cmds) {
  o_state.source.reset();
  newLoad(o_state, o_cmds);
  closeStream(o_state, o_cmds);
  toLog(RowsClear{}, o_state, o_cmds);
  toBookmarks(BookmarksCleared{}, o_state, o_cmds);
  o_cmds.emplace_back(PostRequest{CloseSession{}});
}

// The files are asked of the engine. Time limits that another window gave are
// for its log only.
void afterOpen(const std::vector<ports::FileRef>& i_files, AppState& o_state,
               Cmds& o_cmds) {
  const std::optional<CarriedTime>& carried = o_state.time.carried;
  const bool isItsLog = carried && i_files.size() == 1U &&
                        i_files.front().volume == carried->capture.volume &&
                        i_files.front().path == carried->capture.path;
  toTime(isItsLog ? TimeMsg{TimeCarriedLoaded{}} : TimeCarriedDropped{},
         o_state, o_cmds);
}

// Whether all the files are of the source that shows.
bool isOfSource(const std::vector<ports::FileRef>& i_files,
                const AppState& i_state) {
  return i_state.source &&
         std::ranges::all_of(i_files, [&](const ports::FileRef& i_file) {
           return std::ranges::contains(i_state.source->files, i_file);
         });
}

// Each request that starts a load is counted here, as the engine will count it.
void onFiles(const FilesOut& i_out, AppState& o_state, Cmds& o_cmds) {
  std::visit(mvu::Overloaded{
                 [&o_cmds](const FilesBrowseWanted&) {
                   o_cmds.emplace_back(ChooseFiles{});
                 },
                 // A line is named by its place in the file list, so with
                 // another list no bookmark means anything.
                 [&o_state, &o_cmds](const FilesOpenWanted& i_wanted) {
                   if (!isOfSource(i_wanted.files, o_state)) {
                     o_state.source.reset();
                   }
                   newLoad(o_state, o_cmds);
                   closeStream(o_state, o_cmds);
                   toLog(RowsClear{}, o_state, o_cmds);
                   toBookmarks(BookmarksCleared{}, o_state, o_cmds);
                   o_cmds.emplace_back(PostRequest{OpenFiles{i_wanted.files}});
                   afterOpen(i_wanted.files, o_state, o_cmds);
                 },
                 [&o_state, &o_cmds](const FilesCloseWanted&) {
                   closeLog(o_state, o_cmds);
                 },
             },
             i_out);
}

void toFiles(const FilesMsg& i_msg, AppState& o_state, Cmds& o_cmds) {
  for (const FilesOut& out :
       mvu::Compose::child<FilesUpdate>(o_state.files, i_msg)) {
    onFiles(out, o_state, o_cmds);
  }
}

// Opens a capture as a file, as the explorer would, and says why.
void openAsFile(const ports::FileRef& i_file, std::string i_note,
                AppState& o_state, Cmds& o_cmds) {
  toFiles(FilesChosen{{i_file}}, o_state, o_cmds);
  toFiles(FilesOpenPressed{}, o_state, o_cmds);
  o_state.forkNote = std::move(i_note);
}

// What the explorer asks of the host is done as it is. The files it opens go to
// the files feature, which puts them in order.
void toExplorer(const ExplorerMsg& i_msg, AppState& o_state, Cmds& o_cmds) {
  for (const ExplorerOut& out :
       mvu::Compose::child<ExplorerUpdate>(o_state.explorer, i_msg)) {
    std::visit(mvu::Overloaded{
                   [&o_cmds](const FolderChoiceWanted&) {
                     o_cmds.emplace_back(ChooseFolder{});
                   },
                   [&o_cmds](const FolderListWanted& i_wanted) {
                     o_cmds.emplace_back(ListFolder{i_wanted.folder});
                   },
                   [&o_cmds](const CacheDeleteWanted& i_wanted) {
                     o_cmds.emplace_back(DeleteFolder{i_wanted.folder});
                   },
                   [&o_state, &o_cmds](const ExplorerSaveWanted& i_wanted) {
                     toSave(SavePressed{i_wanted.files}, o_state, o_cmds);
                   },
                   [&o_state, &o_cmds](const CapturesDeleteWanted& i_wanted) {
                     // The log reads the capture of a stream that stopped, and
                     // would lose its rows: it is closed first, as with Close.
                     const bool shown = std::ranges::any_of(
                         i_wanted.files.paths,
                         [&](const std::filesystem::path& i_path) {
                           return o_state.explorer.viewed.contains(
                               i_path.lexically_normal());
                         });
                     if (shown) {
                       closeLog(o_state, o_cmds);
                     }
                     o_cmds.emplace_back(DeleteFiles{i_wanted.files});
                   },
                   [&o_state, &o_cmds](const ExplorerOpenWanted& i_wanted) {
                     toFiles(FilesChosen{i_wanted.files}, o_state, o_cmds);
                   },
                   [&o_cmds](const SourceOpenWanted& i_wanted) {
                     o_cmds.emplace_back(OpenSource{i_wanted.files});
                   },
                   [&o_state, &o_cmds](const SourceSaveWanted& i_wanted) {
                     toSave(SaveSourcePressed{i_wanted.files}, o_state, o_cmds);
                   },
                   [&o_state, &o_cmds](const SourceRemoveWanted& i_wanted) {
                     if (!SaveUpdate::isSaving(o_state.save, i_wanted.source)) {
                       o_cmds.emplace_back(RemoveSource{i_wanted.source});
                     }
                   },
               },
               out);
  }
}

// A stream takes the place of what was open, and is followed from the start.
// Its file is loaded once it is made.
void onStream(const StreamOut& i_out, AppState& o_state, Cmds& o_cmds) {
  std::visit(mvu::Overloaded{
                 [&o_state, &o_cmds](const StreamStartWanted& i_wanted) {
                   if (!i_wanted.join) {
                     toTime(TimeCarriedDropped{}, o_state, o_cmds);
                   }
                   closeLog(o_state, o_cmds);
                   toFiles(FilesReplaced{}, o_state, o_cmds);
                   toLog(RowsFollow{true}, o_state, o_cmds);
                   updateStream(StreamBegan{}, o_state);
                   o_cmds.emplace_back(StartStream{
                       i_wanted.serial, o_state.stream.ticket, i_wanted.join});
                 },
                 [&o_state, &o_cmds](const StreamJoinDropped& i_dropped) {
                   openAsFile(i_dropped.file,
                              std::format("Opened {}, as a file: {}",
                                          base::PathText::utf8(
                                              i_dropped.file.path.filename()),
                                          i_dropped.why.message),
                              o_state, o_cmds);
                 },
                 [&o_cmds](const StreamStopWanted&) {
                   o_cmds.emplace_back(StopStream{});
                 },
                 [&o_state, &o_cmds](const StreamLoadWanted& i_wanted) {
                   newLoad(o_state, o_cmds);
                   o_cmds.emplace_back(PostRequest{OpenFiles{{i_wanted.file}}});
                   toTime(TimeCarriedLoaded{}, o_state, o_cmds);
                 },
                 [&o_cmds](const DevicesRetryWanted&) {
                   o_cmds.emplace_back(RetryDevices{});
                 },
                 [&o_state, &o_cmds](const StreamFollowWanted& i_wanted) {
                   toLog(RowsFollow{i_wanted.following}, o_state, o_cmds);
                 },
             },
             i_out);
}

void toStream(const StreamMsg& i_msg, AppState& o_state, Cmds& o_cmds) {
  for (const StreamOut& out : updateStream(i_msg, o_state)) {
    onStream(out, o_state, o_cmds);
  }
}

// Writes the sets that changed. Settings that do not have the sets yet get all
// of them at their first write, so that no set is lost.
void keepSets(FiltersState& o_filters, const SetsChanged& i_changed,
              Cmds& o_cmds) {
  SetsChanged written = i_changed;
  if (o_filters.writeSets) {
    written.changed.clear();
    for (const NamedFilters& set : o_filters.sets) {
      written.changed.push_back(set.id);
    }
    o_filters.writeSets = false;
  }
  append(o_cmds, AppSettings::filterSets(o_filters, written));
}

// The layers are all of the same extent: the engine checks them on every line,
// now and later.
void onFilters(const FiltersOut& i_out, AppState& o_state, Cmds& o_cmds) {
  std::visit(mvu::Overloaded{
                 [&o_cmds](const FiltersSubmitted& i_submitted) {
                   o_cmds.emplace_back(PostRequest{
                       SetLayer{i_submitted.layer, i_submitted.filters,
                                LAYER_EXTENT_ALL},
                       REQUEST_ORIGIN_FILTERS});
                 },
                 // Sets from a newer build are not written over.
                 [&o_state, &o_cmds](const SetsChanged& i_changed) {
                   if (o_state.filters.keepList) {
                     keepSets(o_state.filters, i_changed, o_cmds);
                   }
                 },
                 [&o_state, &o_cmds](const SetsClosedChanged&) {
                   append(o_cmds, AppSettings::closedSets(o_state.filters));
                 },
                 [&o_state, &o_cmds](const QuickCaseChanged&) {
                   append(o_cmds, AppSettings::quickCase(o_state.filters));
                 },
                 [&o_state, &o_cmds](const QuickRecentChanged& i_changed) {
                   append(o_cmds, AppSettings::quickRecent(o_state.filters,
                                                           i_changed.field));
                 },
             },
             i_out);
}

// Makes the marks of the rows held again, if the filters now mark differently.
void remark(AppState& o_state, Cmds& o_cmds) {
  MarkRules rules = RowMarks::rulesOf(o_state.filters);
  if (RowMarks::same(rules, o_state.marking)) {
    return;
  }
  o_state.marking = std::move(rules);
  toLog(RowsMarked{RowMarks::of(o_state.marking, o_state.log.rows.held)},
        o_state, o_cmds);
  toSearch(SearchRows{RowsMarked{
               RowMarks::of(o_state.marking, o_state.search.results.held)}},
           o_state, o_cmds);
}

void toFilters(const FiltersMsg& i_msg, AppState& o_state, Cmds& o_cmds) {
  for (const FiltersOut& out :
       mvu::Compose::child<FiltersUpdate>(o_state.filters, i_msg)) {
    onFilters(out, o_state, o_cmds);
  }
  remark(o_state, o_cmds);
}

// The engine took a layer: the panels that show it, or one above it, start
// again with a new view. The log is built again where the user is, and a search
// goes on with the same pattern over the same lines.
void layerTaken(const Layer i_layer, AppState& o_state, Cmds& o_cmds) {
  for (uint8_t panel = 0U; panel < PANEL_MAX; ++panel) {
    if (Panels::topLayer(static_cast<Panel>(panel)) >= i_layer) {
      ++o_state.views[panel];
    }
  }
  toBookmarks(BookmarksFiltered{o_state.filters.applied}, o_state, o_cmds);
  toCopy(CopyDropped{PANEL_LOG}, o_state, o_cmds);
  toLog(RowsReload{}, o_state, o_cmds);
  o_state.log.building = LogBuilding{};
  toSearch(SearchRestarted{}, o_state, o_cmds);
}

// What the engine said of a request. The views count only what it takes: until
// then the panels' events are of the view there was, and are wanted.
void onReply(const RequestReplied& i_reply, AppState& o_state, Cmds& o_cmds) {
  if (i_reply.origin == REQUEST_ORIGIN_FILTERS) {
    // The layer sent is in the phase that the answer ends.
    std::optional<Layer> layer;
    if (const auto* const applying =
            std::get_if<FiltersApplying>(&o_state.filters.phase)) {
      layer = applying->layer;
    }
    toFilters(FiltersReplied{i_reply.error}, o_state, o_cmds);
    if (layer && !i_reply.error) {
      layerTaken(*layer, o_state, o_cmds);
    }
  } else if (i_reply.origin == REQUEST_ORIGIN_SEARCH) {
    // A search likewise. None is waited for if a new load dropped it.
    if (o_state.search.sent && !i_reply.error) {
      ++o_state.views[PANEL_SEARCH];
    }
    toSearch(SearchReplied{i_reply.error}, o_state, o_cmds);
  } else if (i_reply.origin == REQUEST_ORIGIN_TIME) {
    const bool isTaken = o_state.time.sent && !i_reply.error;
    if (isTaken) {
      layerTaken(LAYER_TIME, o_state, o_cmds);
    }
    toTime(TimeReplied{i_reply.error}, o_state, o_cmds);
  }
}

// The load an event belongs to.
uint64_t runOf(const Event& i_event) {
  return std::visit([](const auto& i_one) { return i_one.run; }, i_event);
}

// The panel an event with a view belongs to.
Panel panelOf(const Event& i_event) {
  return std::visit(
      [](const auto& i_one) -> Panel {
        if constexpr (requires { i_one.panel; }) {
          return i_one.panel;
        } else {
          return PANEL_LOG;
        }
      },
      i_event);
}

// The view an event of a panel belongs to, or nothing for an event that does
// not belong to one.
std::optional<uint64_t> viewOf(const Event& i_event) {
  return std::visit(
      [](const auto& i_one) -> std::optional<uint64_t> {
        if constexpr (requires { i_one.view; }) {
          return i_one.view;
        } else {
          return std::nullopt;
        }
      },
      i_event);
}

void onPanelProgress(const PanelProgress& i_progress, AppState& o_state,
                     Cmds& o_cmds) {
  if (i_progress.panel == PANEL_SEARCH) {
    toSearch(SearchProgressed{i_progress.linesToCheck, i_progress.linesChecked,
                              i_progress.rowCount},
             o_state, o_cmds);
    return;
  }
  toLog(RowsCounted{i_progress.rowCount}, o_state, o_cmds);
  if (o_state.log.building) {
    o_state.log.building =
        LogBuilding{i_progress.linesChecked, i_progress.linesToCheck};
  }
}

void onRowsReady(const RowsReady& i_ready, AppState& o_state, Cmds& o_cmds) {
  RowsArrived arrived{
      i_ready.ticket,    i_ready.firstRow,
      i_ready.rowCount,  i_ready.rows,
      i_ready.anchorRow, RowMarks::of(o_state.marking, i_ready.rows)};
  if (i_ready.panel == PANEL_SEARCH) {
    toSearch(SearchRows{std::move(arrived)}, o_state, o_cmds);
  } else {
    toLog(std::move(arrived), o_state, o_cmds);
  }
}

// A problem with files, of the load or of the log built from it: whichever of
// files and a stream is shown hears of it.
void onFileError(const std::optional<uint32_t> i_file,
                 const base::Error& i_error, AppState& o_state, Cmds& o_cmds) {
  if (StreamUpdate::isShown(o_state.stream)) {
    toStream(StreamReadFailed{i_error}, o_state, o_cmds);
  } else {
    toFiles(FilesErrored{i_file, i_error}, o_state, o_cmds);
  }
}

void onEvent(const Event& i_event, AppState& o_state, Cmds& o_cmds) {
  const uint64_t run = runOf(i_event);
  if (run < o_state.run) {
    return;  // left over from a load that has been replaced
  }
  if (run > o_state.run) {
    o_state.run = run;
    o_state.views = {};
  }
  // Events of an earlier view are left over from rows that were built again.
  if (const std::optional<uint64_t> view = viewOf(i_event);
      view && *view < o_state.views[panelOf(i_event)]) {
    return;
  }

  std::visit(
      mvu::Overloaded{
          // A load is of files or of a stream, whichever is shown.
          [&o_state, &o_cmds](const LoadProgress& i_progress) {
            if (StreamUpdate::isShown(o_state.stream)) {
              toStream(StreamCounted{i_progress.lineCount}, o_state, o_cmds);
            } else {
              toFiles(FilesProgressed{i_progress}, o_state, o_cmds);
            }
          },
          // This ends a load of files. A stream is told of apart, and the files
          // have nothing loading while one is shown.
          [&o_state, &o_cmds](const LoadFinished&) {
            toFiles(FilesFinished{}, o_state, o_cmds);
          },
          [&o_state, &o_cmds](const EngineError& i_error) {
            // An engine from before the time filter refuses the question for
            // the days. That is not an error of the load.
            if (o_state.time.isAsking && !i_error.fileIndex &&
                i_error.error.code == base::ERROR_CODE_INVALID_ARGUMENT) {
              toTime(TimeDaysRefused{}, o_state, o_cmds);
              return;
            }
            onFileError(i_error.fileIndex, i_error.error, o_state, o_cmds);
          },
          [&o_state, &o_cmds](const PanelProgress& i_progress) {
            onPanelProgress(i_progress, o_state, o_cmds);
          },
          [&o_state, &o_cmds](const PanelFinished& i_finished) {
            if (i_finished.panel == PANEL_SEARCH) {
              toSearch(SearchEnded{}, o_state, o_cmds);
            } else {
              o_state.log.building.reset();
            }
          },
          [&o_state, &o_cmds](const PanelError& i_error) {
            if (i_error.panel == PANEL_SEARCH) {
              toSearch(SearchErrored{i_error.fileIndex, i_error.error}, o_state,
                       o_cmds);
            } else {
              onFileError(i_error.fileIndex, i_error.error, o_state, o_cmds);
            }
          },
          [&o_state, &o_cmds](const RowsReady& i_ready) {
            onRowsReady(i_ready, o_state, o_cmds);
          },
          [&o_state, &o_cmds](const CopyReady& i_ready) {
            toCopy(CopyArrived{i_ready.ticket, i_ready.rows}, o_state, o_cmds);
          },
          [&o_state, &o_cmds](const CacheChecking& i_checking) {
            toFiles(FilesCheckProgressed{i_checking}, o_state, o_cmds);
          },
          [&o_state, &o_cmds](const CacheChecked&) {
            toFiles(FilesChecked{}, o_state, o_cmds);
          },
          // ScanGate gives it to who asked, and the app itself asks nothing.
          [](const ScanDone&) {},
          [&o_state, &o_cmds](const DaysListed& i_listed) {
            toTime(TimeDaysListed{i_listed.ticket, i_listed.days}, o_state,
                   o_cmds);
          },
      },
      i_event);
}

// The files in use: those open, and the one a stream is written to. The
// explorer cannot see them, so it is told when they change.
void tellBusy(AppState& o_state, Cmds& o_cmds) {
  std::set<std::filesystem::path> busy;
  std::set<std::filesystem::path> viewed;
  for (const ports::FileRef& file : o_state.files.open) {
    busy.insert(file.path.lexically_normal());
  }
  const StreamState& stream = o_state.stream;
  if (StreamUpdate::isShown(stream) && !stream.file.path.empty()) {
    // While the stream runs its file is written. Once it has stopped, the file
    // is whole and nothing writes to it: it is free to be opened and saved. The
    // log goes on showing it, so it is not deleted.
    (StreamUpdate::isActive(stream) ? busy : viewed)
        .insert(stream.file.path.lexically_normal());
  }
  if (busy != o_state.explorer.busy || viewed != o_state.explorer.viewed) {
    toExplorer(ExplorerBusyChanged{std::move(busy), std::move(viewed)}, o_state,
               o_cmds);
  }
}

}  // namespace

mvu::Step<AppState, Cmd> AppUpdate::apply(AppState i_state,
                                          const AppMsg& i_msg) {
  Cmds cmds;
  std::visit(
      mvu::Overloaded{
          [&i_state, &cmds](const AppStarted& i_started) {
            toExplorer(ExplorerStarted{i_started.volumes}, i_state, cmds);
            toSave(SaveStarted{i_started.volumes}, i_state, cmds);
            // The filters of older settings move to the sets now. With none
            // to move, nothing is written until a set changes.
            if (i_state.filters.writeSets && i_state.filters.keepList &&
                std::ranges::any_of(i_state.filters.sets,
                                    [](const NamedFilters& i_set) {
                                      return !i_set.items.empty();
                                    })) {
              keepSets(i_state.filters, {}, cmds);
            }
            // The filters that the settings gave.
            toFilters(FiltersApplyPressed{}, i_state, cmds);
          },
          [&i_state, &cmds](const ToBookmarks& i_to) {
            toBookmarks(i_to.msg, i_state, cmds);
          },
          [&i_state, &cmds](const ToExplorer& i_to) {
            toExplorer(i_to.msg, i_state, cmds);
          },
          [&i_state, &cmds](const ToFiles& i_to) {
            toFiles(i_to.msg, i_state, cmds);
          },
          [&i_state, &cmds](const ToFilters& i_to) {
            toFilters(i_to.msg, i_state, cmds);
          },
          [&i_state, &cmds](const ToLog& i_to) {
            toLog(i_to.msg, i_state, cmds);
          },
          [&i_state, &cmds](const ToSave& i_to) {
            toSave(i_to.msg, i_state, cmds);
          },
          [&i_state, &cmds](const ToSearch& i_to) {
            toSearch(i_to.msg, i_state, cmds);
          },
          [&i_state, &cmds](const ToStream& i_to) {
            toStream(i_to.msg, i_state, cmds);
          },
          [&i_state, &cmds](const ToTime& i_to) {
            toTime(i_to.msg, i_state, cmds);
          },
          [&i_state, &cmds](const EngineEvent& i_event) {
            onEvent(i_event.event, i_state, cmds);
          },
          [&i_state, &cmds](const RequestReplied& i_reply) {
            onReply(i_reply, i_state, cmds);
          },
          [&i_state, &cmds](const NewWindowPressed&) {
            if (AppUpdate::canFork(i_state)) {
              cmds.emplace_back(OpenWindow{
                  ForkTicket{i_state.stream.serial, i_state.stream.file.path,
                             i_state.filters.quick, i_state.time.applied.limits}
                      .encode()});
            }
          },
          [&i_state](const NewWindowFailed& i_failed) {
            i_state.forkNote = i_failed.why.message;
          },
          [&i_state, &cmds](const ForkArrived& i_arrived) {
            toFilters(QuickSet{i_arrived.ticket.quick}, i_state, cmds);
            const ports::FileRef capture{ports::VOLUME_ID_CAPTURES,
                                         i_arrived.ticket.capture};
            const TimeLimits& time = i_arrived.ticket.time;
            if (time.from || time.to) {
              toTime(TimeCarried{{time, capture}}, i_state, cmds);
            }
            if (i_arrived.streaming) {
              toStream(StreamJoinWanted{i_arrived.ticket.serial, capture},
                       i_state, cmds);
            } else {
              openAsFile(
                  capture,
                  std::format("Opened {}: the other window had stopped its "
                              "stream",
                              base::PathText::utf8(capture.path.filename())),
                  i_state, cmds);
            }
          },
          [&i_state](const ForkFailed& i_failed) {
            i_state.forkNote =
                std::format("The log of the other window cannot open: {}",
                            i_failed.why.message);
          },
          [&i_state, &cmds](const SourceOpened& i_opened) {
            i_state.sourcesOpened = i_opened.number;
            if (!i_opened.files.empty()) {
              i_state.source =
                  ShownSource{i_opened.source, i_opened.number, i_opened.title,
                              i_opened.files, i_opened.canSave};
              toFiles(FilesGiven{i_opened.files}, i_state, cmds);
            }
          },
          [&i_state, &cmds](const SourceClosed& i_closed) {
            if (i_state.source && i_state.source->number == i_closed.number) {
              toFiles(FilesClosePressed{}, i_state, cmds);
            }
          },
          [&i_state, &cmds](const MaxLinesSet& i_set) {
            if (MaxLines::fits(i_set.lines) &&
                i_state.maxLines.at(i_set.view) != i_set.lines) {
              i_state.maxLines.at(i_set.view) = i_set.lines;
              append(cmds, AppSettings::maxLines(i_state, i_set.view));
            }
          },
          [&i_state, &cmds](const TableBordersSet& i_set) {
            if (i_state.tableBorders != i_set.on) {
              i_state.tableBorders = i_set.on;
              append(cmds, AppSettings::tableBorders(i_state));
            }
          },
          [&i_state, &cmds](const RecentShownSet& i_set) {
            if (i_state.filters.keepsRecent != i_set.on) {
              i_state.filters.keepsRecent = i_set.on;
              i_state.search.keepsRecent = i_set.on;
              append(cmds, AppSettings::recentShown(i_state));
            }
          },
      },
      i_msg);
  tellBusy(i_state, cmds);
  return {std::move(i_state), std::move(cmds)};
}

bool AppUpdate::canFork(const AppState& i_state) {
  return StreamUpdate::isShown(i_state.stream) &&
         !i_state.stream.file.path.empty();
}

bool AppUpdate::canDrop(const AppState& i_state) {
  return !StreamUpdate::isActive(i_state.stream) &&
         !std::holds_alternative<FilesLoading>(i_state.files.phase);
}

}  // namespace iv::logcat
