#include "iv/logcat/app/AppUpdate.h"

#include <cstdint>
#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/app/bookmarks/BookmarksUpdate.h"
#include "iv/logcat/app/copy/CopyUpdate.h"
#include "iv/logcat/app/files/FilesUpdate.h"
#include "iv/logcat/app/filters/FiltersUpdate.h"
#include "iv/logcat/app/log/LogUpdate.h"
#include "iv/logcat/app/rows/RowMarks.h"
#include "iv/logcat/app/search/SearchUpdate.h"
#include "iv/logcat/app/stream/StreamUpdate.h"
#include "iv/mvu/Compose.h"
#include "iv/mvu/Feature.h"
#include "iv/mvu/Overloaded.h"

namespace iv::logcat {

static_assert(mvu::Feature<BookmarksUpdate>);
static_assert(mvu::Feature<CopyUpdate>);
static_assert(mvu::Feature<FilesUpdate>);
static_assert(mvu::Feature<FiltersUpdate>);
static_assert(mvu::Feature<LogUpdate>);
static_assert(mvu::Feature<SearchUpdate>);
static_assert(mvu::Feature<StreamUpdate>);
static_assert(mvu::Feature<AppUpdate>);

namespace {

using Cmds = std::vector<Cmd>;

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

void startCopy(const CopySource i_from, const RowsCopy& i_copy,
               AppState& o_state, Cmds& o_cmds) {
  toCopy(CopyStarted{i_from, i_copy.lines, i_copy.missing, i_copy.cut}, o_state,
         o_cmds);
}

void onLog(const LogOut& i_out, AppState& o_state, Cmds& o_cmds) {
  std::visit(mvu::Overloaded{
                 [&o_cmds](const RowsWanted& i_wanted) {
                   o_cmds.emplace_back(PostRequest{FetchRows{
                       i_wanted.start, i_wanted.count, i_wanted.ticket}});
                 },
                 [&o_state, &o_cmds](const RowsCopy& i_copy) {
                   startCopy(COPY_SOURCE_LOG, i_copy, o_state, o_cmds);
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
          [&o_cmds](const SearchSubmitted& i_submitted) {
            o_cmds.emplace_back(PostRequest{StartSearch{i_submitted.pattern},
                                            REQUEST_ORIGIN_SEARCH});
          },
          // The engine counts a clearing as a search of its own.
          [&o_state, &o_cmds](const SearchCancelled&) {
            ++o_state.searchNumber;
            o_cmds.emplace_back(PostRequest{ClearSearch{}});
          },
          [&o_cmds](const SearchRowsWanted& i_wanted) {
            o_cmds.emplace_back(PostRequest{
                FetchResults{i_wanted.wanted.start, i_wanted.wanted.count,
                             i_wanted.wanted.ticket}});
          },
          [&o_state, &o_cmds](const SearchCopyWanted& i_wanted) {
            startCopy(COPY_SOURCE_RESULTS, i_wanted.copy, o_state, o_cmds);
          },
          // What was being copied from them will not be answered.
          [&o_state, &o_cmds](const SearchResultsDropped&) {
            toCopy(CopyDropped{COPY_SOURCE_RESULTS}, o_state, o_cmds);
          },
          [&o_state, &o_cmds](const SearchResultOpened& i_opened) {
            toLog(RowsReveal{i_opened.line}, o_state, o_cmds);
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

// A load is on its way: count it, and drop the search, as the engine does.
void newLoad(AppState& o_state, Cmds& o_cmds) {
  ++o_state.run;
  o_state.searchNumber = 0U;
  toSearch(SearchReset{}, o_state, o_cmds);
  toCopy(CopyDropped{COPY_SOURCE_LOG}, o_state, o_cmds);
}

// Applies a message to the stream feature. What it asks of the others is done
// by onStream.
std::vector<StreamOut> updateStream(const StreamMsg& i_msg, AppState& o_state) {
  return mvu::Compose::child<StreamUpdate>(o_state.stream, i_msg);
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
                   newLoad(o_state, o_cmds);
                   updateStream(StreamClosed{}, o_state);
                   toLog(RowsClear{}, o_state, o_cmds);
                   toBookmarks(BookmarksCleared{}, o_state, o_cmds);
                   o_cmds.emplace_back(PostRequest{OpenFiles{i_wanted.paths}});
                 },
                 [&o_state, &o_cmds](const FilesCloseWanted&) {
                   newLoad(o_state, o_cmds);
                   updateStream(StreamClosed{}, o_state);
                   toLog(RowsClear{}, o_state, o_cmds);
                   toBookmarks(BookmarksCleared{}, o_state, o_cmds);
                   o_cmds.emplace_back(PostRequest{CloseSession{}});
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

// A stream takes the place of what was open, and is followed from the start.
void onStream(const StreamOut& i_out, AppState& o_state, Cmds& o_cmds) {
  std::visit(
      mvu::Overloaded{
          [&o_state, &o_cmds](const StreamStartWanted& i_wanted) {
            newLoad(o_state, o_cmds);
            toFiles(FilesReplaced{}, o_state, o_cmds);
            toLog(RowsClear{}, o_state, o_cmds);
            toLog(RowsFollow{true}, o_state, o_cmds);
            toBookmarks(BookmarksCleared{}, o_state, o_cmds);
            updateStream(StreamBegan{o_state.run}, o_state);
            o_cmds.emplace_back(PostRequest{StartStream{i_wanted.serial}});
          },
          [&o_cmds](const StreamStopWanted&) {
            o_cmds.emplace_back(PostRequest{StopStream{}});
          },
          [&o_cmds](const DevicesRetryWanted&) {
            o_cmds.emplace_back(PostRequest{RetryDevices{}});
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

void onFilters(const FiltersOut& i_out, const AppState& i_state, Cmds& o_cmds) {
  std::visit(
      [&i_state, &o_cmds](const FiltersSubmitted& i_submitted) {
        // With nothing open the engine only keeps the set.
        o_cmds.emplace_back(
            PostRequest{SetFilters{i_submitted.filters}, REQUEST_ORIGIN_FILTERS,
                        !i_state.files.open.empty() ||
                            StreamUpdate::isShown(i_state.stream)});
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

// The load a request starts is counted once the engine has taken it. Until then
// the load there is goes on, and its events are wanted.
void onReply(const RequestReplied& i_reply, AppState& o_state, Cmds& o_cmds) {
  if (i_reply.origin == REQUEST_ORIGIN_FILTERS) {
    toFilters(FiltersReplied{i_reply.error}, o_state, o_cmds);
    if (!i_reply.error) {
      toBookmarks(BookmarksFiltered{o_state.filters.applied}, o_state, o_cmds);
    }
    if (i_reply.startedLoad) {
      newLoad(o_state, o_cmds);
      toFiles(FilesReloading{}, o_state, o_cmds);
      updateStream(StreamReloading{}, o_state);
      toLog(RowsReload{}, o_state, o_cmds);
    }
  } else if (i_reply.origin == REQUEST_ORIGIN_SEARCH) {
    // A search likewise. None is waited for if a new load dropped it.
    if (o_state.search.sent && !i_reply.error) {
      ++o_state.searchNumber;
    }
    toSearch(SearchReplied{i_reply.error}, o_state, o_cmds);
  }
}

// Whether an event of a search is of the newest one.
bool isNewest(const uint64_t i_search, AppState& o_state) {
  if (i_search < o_state.searchNumber) {
    return false;
  }
  o_state.searchNumber = i_search;
  return true;
}

// The load an event belongs to, or 0 for one that belongs to none.
uint64_t runOf(const Event& i_event) {
  return std::visit(
      [](const auto& i_one) -> uint64_t {
        if constexpr (requires { i_one.run; }) {
          return i_one.run;
        } else {
          return 0U;
        }
      },
      i_event);
}

void onEvent(const Event& i_event, AppState& o_state, Cmds& o_cmds) {
  // The devices belong to no load, and a stream is told of by the load it began
  // with, which a change of filters leaves behind.
  if (const auto* const list = std::get_if<DeviceList>(&i_event)) {
    toStream(DevicesListed{*list}, o_state, o_cmds);
    return;
  }
  if (const auto* const change = std::get_if<StreamChanged>(&i_event)) {
    toStream(StreamReported{*change}, o_state, o_cmds);
    return;
  }
  const uint64_t run = runOf(i_event);
  if (run < o_state.run) {
    return;  // left over from a load that has been replaced
  }
  if (run > o_state.run) {
    o_state.run = run;
    o_state.searchNumber = 0U;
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
            if (StreamUpdate::isShown(o_state.stream)) {
              toStream(StreamReadFailed{i_error.error}, o_state, o_cmds);
            } else {
              toFiles(FilesErrored{i_error.fileIndex, i_error.error}, o_state,
                      o_cmds);
            }
          },
          [&o_state, &o_cmds](const RowCountChanged& i_changed) {
            toLog(RowsCounted{i_changed.rowCount}, o_state, o_cmds);
          },
          [&o_state, &o_cmds](const RowsReady& i_ready) {
            toLog(RowsArrived{i_ready.ticket, i_ready.firstRow,
                              i_ready.rowCount, i_ready.rows, i_ready.anchorRow,
                              RowMarks::of(o_state.marking, i_ready.rows)},
                  o_state, o_cmds);
          },
          [&o_state, &o_cmds](const CopyReady& i_ready) {
            toCopy(CopyArrived{i_ready.ticket, i_ready.rows}, o_state, o_cmds);
          },
          [&o_state, &o_cmds](const SearchProgress& i_progress) {
            if (isNewest(i_progress.search, o_state)) {
              toSearch(SearchProgressed{i_progress.rowsCovered,
                                        i_progress.rowsSearched,
                                        i_progress.hitCount},
                       o_state, o_cmds);
            }
          },
          [&o_state, &o_cmds](const SearchFinished& i_finished) {
            if (isNewest(i_finished.search, o_state)) {
              toSearch(SearchEnded{}, o_state, o_cmds);
            }
          },
          [&o_state, &o_cmds](const ResultsReady& i_ready) {
            if (isNewest(i_ready.search, o_state)) {
              toSearch(SearchRows{RowsArrived{
                           i_ready.ticket, i_ready.firstRow, i_ready.rowCount,
                           i_ready.rows, i_ready.anchorRow,
                           RowMarks::of(o_state.marking, i_ready.rows)}},
                       o_state, o_cmds);
            }
          },
          [&o_state, &o_cmds](const SearchError& i_error) {
            if (isNewest(i_error.search, o_state)) {
              toSearch(SearchErrored{i_error.fileIndex, i_error.error}, o_state,
                       o_cmds);
            }
          },
          // Returned above.
          [](const DeviceList&) {},
          [](const StreamChanged&) {},
      },
      i_event);
}

}  // namespace

mvu::Step<AppState, Cmd> AppUpdate::apply(AppState i_state,
                                          const AppMsg& i_msg) {
  Cmds cmds;
  std::visit(mvu::Overloaded{
                 [&i_state, &cmds](const ToBookmarks& i_to) {
                   toBookmarks(i_to.msg, i_state, cmds);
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
                 [&i_state, &cmds](const ToSearch& i_to) {
                   toSearch(i_to.msg, i_state, cmds);
                 },
                 [&i_state, &cmds](const ToStream& i_to) {
                   toStream(i_to.msg, i_state, cmds);
                 },
                 [&i_state, &cmds](const EngineEvent& i_event) {
                   onEvent(i_event.event, i_state, cmds);
                 },
                 [&i_state, &cmds](const RequestReplied& i_reply) {
                   onReply(i_reply, i_state, cmds);
                 },
             },
             i_msg);
  return {std::move(i_state), std::move(cmds)};
}

}  // namespace iv::logcat
