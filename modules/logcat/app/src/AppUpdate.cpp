#include "iv/logcat/app/AppUpdate.h"

#include <cstdint>
#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/app/files/FilesUpdate.h"
#include "iv/mvu/Compose.h"
#include "iv/mvu/Feature.h"
#include "iv/mvu/Overloaded.h"

namespace iv::logcat {

static_assert(mvu::Feature<FilesUpdate>);
static_assert(mvu::Feature<AppUpdate>);

namespace {

using Cmds = std::vector<Cmd>;

// Each request that starts a load is counted here, as the engine will count it.
void onFiles(const FilesOut& i_out, AppState& o_state, Cmds& o_cmds) {
  std::visit(mvu::Overloaded{
                 [&o_cmds](const FilesBrowseWanted&) {
                   o_cmds.emplace_back(ChooseFiles{});
                 },
                 [&o_state, &o_cmds](const FilesOpenWanted& i_wanted) {
                   ++o_state.run;
                   o_cmds.emplace_back(PostRequest{OpenFiles{i_wanted.paths}});
                 },
                 [&o_state, &o_cmds](const FilesCloseWanted&) {
                   ++o_state.run;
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

void onEvent(const Event& i_event, AppState& o_state, Cmds& o_cmds) {
  const uint64_t run =
      std::visit([](const auto& i_one) { return i_one.run; }, i_event);
  if (run < o_state.run) {
    return;  // left over from a load that has been replaced
  }
  o_state.run = run;

  std::visit(
      mvu::Overloaded{
          [&o_state, &o_cmds](const LoadProgress& i_progress) {
            toFiles(FilesProgressed{i_progress}, o_state, o_cmds);
          },
          [&o_state, &o_cmds](const LoadFinished&) {
            toFiles(FilesFinished{}, o_state, o_cmds);
          },
          [&o_state, &o_cmds](const EngineError& i_error) {
            toFiles(FilesErrored{i_error.fileIndex, i_error.error}, o_state,
                    o_cmds);
          },
          // For the lists of rows and the search, which are not built yet.
          [](const RowCountChanged&) {},
          [](const RowsReady&) {},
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
                 [&i_state, &cmds](const EngineEvent& i_event) {
                   onEvent(i_event.event, i_state, cmds);
                 },
             },
             i_msg);
  return {std::move(i_state), std::move(cmds)};
}

}  // namespace iv::logcat
