#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/app/explorer/ExplorerRows.h"
#include "iv/logcat/app/explorer/ExplorerUpdate.h"
#include "iv/mvu/Compose.h"

namespace iv::logcat {
namespace {

namespace fs = std::filesystem;

std::vector<ExplorerOut> apply(ExplorerState& o_state, const ExplorerMsg& i_msg) {
  return mvu::Compose::child<ExplorerUpdate>(o_state, i_msg);
}

template <class Out>
const Out* find(const std::vector<ExplorerOut>& i_outs) {
  for (const ExplorerOut& out : i_outs) {
    if (const auto* const one = std::get_if<Out>(&out)) {
      return one;
    }
  }
  return nullptr;
}

ExplorerEntry file(const std::string& i_name, const uint64_t i_size = 1U) {
  return {i_name, false, i_size};
}

ExplorerEntry folder(const std::string& i_name) { return {i_name, true, 0U}; }

// A root that is listed:
//   /logs/ .iv_cache/  2026-12/  b.log  a.log
//   /logs/2026-12/ x.log  y.log
ExplorerState opened() {
  ExplorerState state;
  apply(state, ExplorerStarted{true, std::nullopt});
  apply(state, FolderChosen{fs::path("/logs")});
  apply(state, FolderListed{"/logs",
                            FolderListing{{file("b.log"), folder("2026-12"),
                                           file("a.log"), folder(".iv_cache")}}});
  return state;
}

// The same, with 2026-12 open and listed.
ExplorerState deeper() {
  ExplorerState state = opened();
  apply(state, NodeToggled{"/logs/2026-12"});
  apply(state, FolderListed{"/logs/2026-12",
                            FolderListing{{file("y.log"), file("x.log")}}});
  return state;
}

std::vector<std::string> shown(const ExplorerState& i_state) {
  std::vector<std::string> names;
  for (const ExplorerRow& row : ExplorerRows::of(i_state)) {
    names.push_back(std::string(row.depth, '-') + row.name.generic_string());
  }
  return names;
}

using Names = std::vector<std::string>;

}  // namespace

TEST_CASE("A folder is asked for only where folders can be chosen") {
  ExplorerState state;
  REQUIRE(apply(state, FolderPressed{}).empty());
  apply(state, ExplorerStarted{true, std::nullopt});
  REQUIRE(find<FolderChoiceWanted>(apply(state, FolderPressed{})) != nullptr);
}

TEST_CASE("A chosen folder becomes a root, open and listed") {
  ExplorerState state;
  const auto out = apply(state, FolderChosen{fs::path("/logs/")});
  const auto* const wanted = find<FolderListWanted>(out);
  REQUIRE(wanted != nullptr);
  REQUIRE(wanted->path == fs::path("/logs"));
  REQUIRE(state.roots.size() == 1U);
  REQUIRE(state.expanded.contains("/logs"));
  REQUIRE(shown(state) == Names{"/logs"});
  REQUIRE(ExplorerRows::of(state).front().loading);
  // The same folder, or none, changes nothing.
  REQUIRE(apply(state, FolderChosen{fs::path("/logs")}).empty());
  REQUIRE(apply(state, FolderChosen{std::nullopt}).empty());
  REQUIRE(state.roots.size() == 1U);
}

TEST_CASE("A listing shows folders first, then names") {
  REQUIRE(shown(opened()) ==
          Names{"/logs", "-.iv_cache", "-2026-12", "-a.log", "-b.log"});
}

TEST_CASE("A listing that nobody asked for is dropped") {
  ExplorerState state = opened();
  apply(state, FolderListed{"/other", FolderListing{{file("z.log")}}});
  REQUIRE(!state.listings.contains("/other"));
  // And one that came twice.
  apply(state, FolderListed{"/logs", FolderListing{{file("z.log")}}});
  REQUIRE(shown(state).size() == 5U);
}

TEST_CASE("A listing past the limit keeps the first entries and counts the rest") {
  ExplorerState state;
  apply(state, FolderChosen{fs::path("/big")});
  FolderListing listing;
  for (size_t i = 0U; i < EXPLORER_ENTRY_LIMIT + 5U; ++i) {
    listing.entries.push_back(file(std::to_string(1000000U + i)));
  }
  apply(state, FolderListed{"/big", listing});
  const auto rows = ExplorerRows::of(state);
  REQUIRE(rows.size() == EXPLORER_ENTRY_LIMIT + 2U);
  REQUIRE(rows.back().kind == EXPLORER_ROW_MORE);
  REQUIRE(rows.back().hidden == 5U);
}

TEST_CASE("A failed listing is shown in place of the folder's content") {
  ExplorerState state;
  apply(state, FolderChosen{fs::path("/gone")});
  apply(state, FolderListed{"/gone", std::unexpected(base::Error{
                                         base::ERROR_CODE_NOT_FOUND, "gone"})});
  const auto rows = ExplorerRows::of(state);
  REQUIRE(rows.size() == 2U);
  REQUIRE(rows.back().kind == EXPLORER_ROW_FAILED);
  REQUIRE(rows.back().error->message == "gone");
}

TEST_CASE("A folder is listed when first opened, and not again") {
  ExplorerState state = opened();
  const auto first = apply(state, NodeToggled{"/logs/2026-12"});
  REQUIRE(find<FolderListWanted>(first) != nullptr);
  apply(state, FolderListed{"/logs/2026-12", FolderListing{{file("x.log")}}});
  REQUIRE(shown(state).size() == 6U);
  apply(state, NodeToggled{"/logs/2026-12"});  // closed
  REQUIRE(shown(state).size() == 5U);
  REQUIRE(apply(state, NodeToggled{"/logs/2026-12"}).empty());  // kept
  REQUIRE(shown(state).size() == 6U);
  // A file, or something unknown, does not open.
  REQUIRE(apply(state, NodeToggled{"/logs/a.log"}).empty());
  REQUIRE(apply(state, NodeToggled{"/nowhere"}).empty());
}

TEST_CASE("Refreshing lists a folder again") {
  ExplorerState state = opened();
  const auto out = apply(state, Refreshed{"/logs"});
  REQUIRE(find<FolderListWanted>(out) != nullptr);
  REQUIRE(ExplorerRows::of(state).front().loading);
  apply(state, FolderListed{"/logs", FolderListing{{file("new.log")}}});
  REQUIRE(shown(state) == Names{"/logs", "-new.log"});
}

TEST_CASE("Ticking a file, and ticking it again") {
  ExplorerState state = opened();
  apply(state, NodeTicked{"/logs/a.log"});
  REQUIRE(state.ticked.contains("/logs/a.log"));
  apply(state, NodeTicked{"/logs/a.log"});
  REQUIRE(state.ticked.empty());
  // Only a file that is listed can be ticked.
  apply(state, NodeTicked{"/logs/nothing.log"});
  REQUIRE(state.ticked.empty());
}

TEST_CASE("Ticking a folder ticks the files listed under it, then unticks them") {
  ExplorerState state = deeper();
  apply(state, NodeTicked{"/logs"});
  REQUIRE(state.ticked.size() == 4U);
  REQUIRE(ExplorerRows::of(state).front().ticked);
  apply(state, NodeTicked{"/logs/a.log"});
  REQUIRE(!ExplorerRows::of(state).front().ticked);
  apply(state, NodeTicked{"/logs"});  // some were not: all are
  REQUIRE(state.ticked.size() == 4U);
  apply(state, NodeTicked{"/logs"});
  REQUIRE(state.ticked.empty());
}

TEST_CASE("A folder that is not listed ticks nothing") {
  ExplorerState state = opened();
  apply(state, NodeTicked{"/logs/2026-12"});
  REQUIRE(state.ticked.empty());
}

TEST_CASE("Opening sends the ticked files and clears the ticks") {
  ExplorerState state = deeper();
  REQUIRE(apply(state, OpenPressed{}).empty());
  apply(state, NodeTicked{"/logs/b.log"});
  apply(state, NodeTicked{"/logs/2026-12/x.log"});
  const auto out = apply(state, OpenPressed{});
  const auto* const wanted = find<ExplorerOpenWanted>(out);
  REQUIRE(wanted != nullptr);
  REQUIRE(wanted->paths.size() == 2U);
  REQUIRE(state.ticked.empty());
}

TEST_CASE("A file double-clicked opens alone, and a folder does not") {
  ExplorerState state = opened();
  apply(state, NodeTicked{"/logs/b.log"});
  const auto out = apply(state, FileOpened{"/logs/a.log"});
  const auto* const wanted = find<ExplorerOpenWanted>(out);
  REQUIRE(wanted != nullptr);
  REQUIRE(wanted->paths == std::vector<fs::path>{"/logs/a.log"});
  REQUIRE(state.ticked.size() == 1U);
  REQUIRE(apply(state, FileOpened{"/logs/2026-12"}).empty());
}

TEST_CASE("A file gone from a folder is no longer ticked") {
  ExplorerState state = opened();
  apply(state, NodeTicked{"/logs/a.log"});
  apply(state, NodeTicked{"/logs/b.log"});
  apply(state, Refreshed{"/logs"});
  apply(state, FolderListed{"/logs", FolderListing{{file("b.log")}}});
  REQUIRE(state.ticked == std::set<fs::path>{"/logs/b.log"});
}

TEST_CASE("Closing a root forgets all under it") {
  ExplorerState state = deeper();
  apply(state, NodeTicked{"/logs"});
  apply(state, RootRemoved{"/logs"});
  REQUIRE(state.roots.empty());
  REQUIRE(state.listings.empty());
  REQUIRE(state.expanded.empty());
  REQUIRE(state.ticked.empty());
  REQUIRE(ExplorerRows::of(state).empty());
}

TEST_CASE("The folder of earlier streams is the first root, and stays") {
  ExplorerState state;
  apply(state, FolderChosen{fs::path("/logs")});
  apply(state, ExplorerStarted{true, fs::path("/app/temp-live-run")});
  REQUIRE(state.roots.size() == 2U);
  const auto rows = ExplorerRows::of(state);
  REQUIRE(rows.front().name == fs::path(PAST_STREAMING_LABEL));
  REQUIRE(rows.front().permanent);
  REQUIRE(!rows.back().permanent);
  apply(state, RootRemoved{"/app/temp-live-run"});
  REQUIRE(state.roots.size() == 2U);
  // Opened, it is listed.
  const auto out = apply(state, NodeToggled{"/app/temp-live-run"});
  REQUIRE(find<FolderListWanted>(out) != nullptr);
}

TEST_CASE("The folder of earlier streams is empty before the first stream") {
  ExplorerState state;
  apply(state, ExplorerStarted{true, fs::path("/app/temp-live-run")});
  apply(state, NodeToggled{"/app/temp-live-run"});
  apply(state, FolderListed{"/app/temp-live-run",
                            std::unexpected(base::Error{
                                base::ERROR_CODE_NOT_FOUND, "missing"})});
  const auto rows = ExplorerRows::of(state);
  REQUIRE(rows.size() == 1U);  // no error row
  REQUIRE(std::holds_alternative<ListingDone>(
      state.listings.at("/app/temp-live-run")));
  // Any other folder that is missing is an error.
  apply(state, FolderChosen{fs::path("/gone")});
  apply(state, FolderListed{"/gone", std::unexpected(base::Error{
                                         base::ERROR_CODE_NOT_FOUND, "gone"})});
  REQUIRE(ExplorerRows::of(state).back().kind == EXPLORER_ROW_FAILED);
}

TEST_CASE("Only a folder of caches can be deleted, and only after asking") {
  ExplorerState state = opened();
  apply(state, CacheDeletePressed{"/logs/2026-12"});
  REQUIRE(!state.deleting);
  apply(state, CacheDeletePressed{"/logs/a.log"});
  REQUIRE(!state.deleting);
  REQUIRE(ExplorerRows::of(state)[1].deletable);
  REQUIRE(!ExplorerRows::of(state)[2].deletable);

  apply(state, CacheDeletePressed{"/logs/.iv_cache"});
  REQUIRE(state.deleting.has_value());
  // Nothing is asked of the host before the user agrees.
  apply(state, CacheDeleteCancelled{});
  REQUIRE(!state.deleting);
  REQUIRE(apply(state, CacheDeleteConfirmed{}).empty());

  apply(state, CacheDeletePressed{"/logs/.iv_cache"});
  const auto out = apply(state, CacheDeleteConfirmed{});
  const auto* const wanted = find<CacheDeleteWanted>(out);
  REQUIRE(wanted != nullptr);
  REQUIRE(wanted->path == fs::path("/logs/.iv_cache"));
  // Once under way, it cannot be cancelled or asked again.
  apply(state, CacheDeleteCancelled{});
  REQUIRE(state.deleting.has_value());
  REQUIRE(apply(state, CacheDeleteConfirmed{}).empty());
}

TEST_CASE("A deleted folder of caches goes, and its folder is listed again") {
  ExplorerState state = opened();
  apply(state, CacheDeletePressed{"/logs/.iv_cache"});
  apply(state, CacheDeleteConfirmed{});
  const auto out = apply(state, CacheDeleted{"/logs/.iv_cache", std::nullopt});
  const auto* const wanted = find<FolderListWanted>(out);
  REQUIRE(wanted != nullptr);
  REQUIRE(wanted->path == fs::path("/logs"));
  REQUIRE(!state.deleting);
  REQUIRE(!state.problem);
  apply(state, FolderListed{"/logs", FolderListing{{file("a.log")}}});
  REQUIRE(shown(state) == Names{"/logs", "-a.log"});
}

TEST_CASE("A folder of caches that cannot be deleted stays, with the reason") {
  ExplorerState state = opened();
  apply(state, CacheDeletePressed{"/logs/.iv_cache"});
  apply(state, CacheDeleteConfirmed{});
  const auto out = apply(
      state, CacheDeleted{"/logs/.iv_cache",
                          base::Error{base::ERROR_CODE_IO, "in use"}});
  REQUIRE(out.empty());
  REQUIRE(!state.deleting);
  REQUIRE(state.problem->message == "in use");
  REQUIRE(shown(state).size() == 5U);
  apply(state, ExplorerProblemDismissed{});
  REQUIRE(!state.problem);
}

TEST_CASE("A reply about a deletion nobody asked for is ignored") {
  ExplorerState state = opened();
  apply(state, CacheDeleted{"/logs/.iv_cache", std::nullopt});
  REQUIRE(shown(state).size() == 5U);
}

}  // namespace iv::logcat
