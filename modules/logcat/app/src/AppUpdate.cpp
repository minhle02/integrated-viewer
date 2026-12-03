#include "iv/logcat/app/AppUpdate.h"

#include <cstdint>
#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/app/files/FilesUpdate.h"
#include "iv/logcat/app/filters/FiltersUpdate.h"
#include "iv/logcat/app/log/LogUpdate.h"
#include "iv/mvu/Compose.h"
#include "iv/mvu/Feature.h"
#include "iv/mvu/Overloaded.h"

namespace iv::logcat {

static_assert(mvu::Feature<FilesUpdate>);
static_assert(mvu::Feature<FiltersUpdate>);
static_assert(mvu::Feature<LogUpdate>);
static_assert(mvu::Feature<AppUpdate>);

namespace {

using Cmds = std::vector<Cmd>;

void onLog(const LogOut& i_out, Cmds& o_cmds) {
  std::visit(
      [&o_cmds](const RowsWanted& i_wanted) {
        o_cmds.emplace_back(PostRequest{
            FetchRows{i_wanted.start, i_wanted.count, i_wanted.ticket}});
      },
      i_out);
}

void toLog(const LogMsg& i_msg, AppState& o_state, Cmds& o_cmds) {
  for (const LogOut& out : mvu::Compose::child<LogUpdate>(o_state.log, i_msg)) {
    onLog(out, o_cmds);
  }
}

// Each request that starts a load is counted here, as the engine will count it.
void onFiles(const FilesOut& i_out, AppState& o_state, Cmds& o_cmds) {
  std::visit(mvu::Overloaded{
                 [&o_cmds](const FilesBrowseWanted&) {
                   o_cmds.emplace_back(ChooseFiles{});
                 },
                 [&o_state, &o_cmds](const FilesOpenWanted& i_wanted) {
                   ++o_state.run;
                   toLog(RowsClear{}, o_state, o_cmds);
                   o_cmds.emplace_back(PostRequest{OpenFiles{i_wanted.paths}});
                 },
                 [&o_state, &o_cmds](const FilesCloseWanted&) {
                   ++o_state.run;
                   toLog(RowsClear{}, o_state, o_cmds);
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

void onFilters(const FiltersOut& i_out, const AppState& i_state, Cmds& o_cmds) {
  std::visit(
      [&i_state, &o_cmds](const FiltersSubmitted& i_submitted) {
        // With nothing open the engine only keeps the set.
        o_cmds.emplace_back(PostRequest{SetFilters{i_submitted.filters},
                                        REQUEST_ORIGIN_FILTERS,
                                        !i_state.files.open.empty()});
      },
      i_out);
}

void toFilters(const FiltersMsg& i_msg, AppState& o_state, Cmds& o_cmds) {
  for (const FiltersOut& out :
       mvu::Compose::child<FiltersUpdate>(o_state.filters, i_msg)) {
    onFilters(out, o_state, o_cmds);
  }
}

// The load a request starts is counted once the engine has taken it. Until then
// the load there is goes on, and its events are wanted.
void onReply(const RequestReplied& i_reply, AppState& o_state, Cmds& o_cmds) {
  if (i_reply.origin != REQUEST_ORIGIN_FILTERS) {
    return;
  }
  toFilters(FiltersReplied{i_reply.error}, o_state, o_cmds);
  if (i_reply.startedLoad) {
    ++o_state.run;
    toFiles(FilesReloading{}, o_state, o_cmds);
    toLog(RowsReload{}, o_state, o_cmds);
  }
}

void onEvent(const Event& i_event, AppState& o_state, Cmds& o_cmds) {
  const uint64_t run =
      std::visit([](const auto& i_one) { return i_one.run; }, i_event);
  if (run < o_state.run) {
    return;  // left over from a load that has been replaced
  }
  o_state.run = run;

  std::visit(mvu::Overloaded{
                 [&o_state, &o_cmds](const LoadProgress& i_progress) {
                   toFiles(FilesProgressed{i_progress}, o_state, o_cmds);
                 },
                 [&o_state, &o_cmds](const LoadFinished&) {
                   toFiles(FilesFinished{}, o_state, o_cmds);
                 },
                 [&o_state, &o_cmds](const EngineError& i_error) {
                   toFiles(FilesErrored{i_error.fileIndex, i_error.error},
                           o_state, o_cmds);
                 },
                 [&o_state, &o_cmds](const RowCountChanged& i_changed) {
                   toLog(RowsCounted{i_changed.rowCount}, o_state, o_cmds);
                 },
                 [&o_state, &o_cmds](const RowsReady& i_ready) {
                   toLog(RowsArrived{i_ready.ticket, i_ready.firstRow,
                                     i_ready.rowCount, i_ready.rows,
                                     i_ready.anchorRow},
                         o_state, o_cmds);
                 },
                 // For the search, which is not built yet.
                 [](const SearchProgress&) {},
                 [](const SearchFinished&) {},
                 [](const ResultsReady&) {},
                 [](const SearchError&) {},
             },
             i_event);
}

}  // namespace

mvu::Step<AppState, Cmd> AppUpdate::apply(AppState i_state,
                                          const AppMsg& i_msg) {
  Cmds cmds;
  std::visit(mvu::Overloaded{
                 [&i_state, &cmds](const ToFiles& i_to) {
                   toFiles(i_to.msg, i_state, cmds);
                 },
                 [&i_state, &cmds](const ToFilters& i_to) {
                   toFilters(i_to.msg, i_state, cmds);
                 },
                 [&i_state, &cmds](const ToLog& i_to) {
                   toLog(i_to.msg, i_state, cmds);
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
