#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/app/explorer/ExplorerRows.h"
#include "iv/logcat/app/explorer/ExplorerUpdate.h"
#include "iv/mvu/Compose.h"
#include "support/Required.h"

namespace iv::logcat {
namespace {

namespace fs = std::filesystem;

std::vector<ExplorerOut> apply(ExplorerState& o_state,
                               const ExplorerMsg& i_msg) {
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

// The volumes as the apps describe them.
VolumeSpec disk() {
  VolumeSpec spec;
  spec.id = ports::VOLUME_ID_FILES;
  spec.opensFolders = true;
  spec.deletesCaches = true;
  return spec;
}

VolumeSpec captures() {
  VolumeSpec spec;
  spec.id = ports::VOLUME_ID_CAPTURES;
  spec.root = "/app/temp-live-run";
  spec.label = "past-streaming-data";
  spec.save = SAVE_KIND_FILE;
  spec.deletesFiles = true;
  return spec;
}

VolumeSpec host() {
  VolumeSpec spec;
  spec.id = ports::VOLUME_ID_HOST;
  spec.root = "android-logs";
  spec.save = SAVE_KIND_DOWNLOAD;
  return spec;
}

// In these tests a path tells the volume: the captures are in
// /app/temp-live-run, the host's files in android-logs, and all else is on the
// disk.
ports::VolumeId volumeAt(const std::string& i_path) {
  if (i_path.starts_with("/app/temp-live-run")) {
    return ports::VOLUME_ID_CAPTURES;
  }
  return i_path.starts_with("android-logs") ? ports::VOLUME_ID_HOST
                                            : ports::VOLUME_ID_FILES;
}

FolderRef folderAt(const std::string& i_path) {
  return {volumeAt(i_path), i_path};
}

ports::FileRef fileAt(const std::string& i_path) {
  return {volumeAt(i_path), i_path};
}

// An app with only the disk.
ExplorerState started() {
  ExplorerState state;
  apply(state, ExplorerStarted{{disk()}});
  return state;
}

// A root that is listed:
//   /logs/ .iv_cache/  2026-12/  b.log  a.log
//   /logs/2026-12/ x.log  y.log
ExplorerState opened() {
  ExplorerState state = started();
  apply(state, FolderChosen{fs::path("/logs")});
  apply(state,
        FolderListed{folderAt("/logs"),
                     FolderListing{{file("b.log"), folder("2026-12"),
                                    file("a.log"), folder(".iv_cache")}}});
  return state;
}

// The same, with 2026-12 open and listed.
ExplorerState deeper() {
  ExplorerState state = opened();
  apply(state, FolderToggled{folderAt("/logs/2026-12")});
  apply(state, FolderListed{folderAt("/logs/2026-12"),
                            FolderListing{{file("y.log"), file("x.log")}}});
  return state;
}

// The folder of earlier streams, open and listed, with a folder of another
// root beside it:
//   /app/temp-live-run/ c1.log (10) c2.log (20) c3.log (30)
//   /logs/ a.log
ExplorerState withCaptures() {
  ExplorerState state;
  apply(state, ExplorerStarted{{captures(), disk()}});
  apply(state, FolderToggled{folderAt("/app/temp-live-run")});
  apply(state,
        FolderListed{folderAt("/app/temp-live-run"),
                     FolderListing{{file("c1.log", 10U), file("c2.log", 20U),
                                    file("c3.log", 30U)}}});
  apply(state, FolderChosen{fs::path("/logs")});
  apply(state, FolderListed{folderAt("/logs"), FolderListing{{file("a.log")}}});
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
  apply(state, ExplorerStarted{{disk()}});
  REQUIRE(find<FolderChoiceWanted>(apply(state, FolderPressed{})) != nullptr);
}

TEST_CASE("A chosen folder becomes a root, open and listed") {
  ExplorerState state = started();
  const auto out = apply(state, FolderChosen{fs::path("/logs/")});
  const auto* const wanted = find<FolderListWanted>(out);
  REQUIRE(wanted != nullptr);
  REQUIRE(wanted->folder == folderAt("/logs"));
  REQUIRE(state.roots.size() == 1U);
  REQUIRE(state.expanded.contains(folderAt("/logs")));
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
  apply(state,
        FolderListed{folderAt("/other"), FolderListing{{file("z.log")}}});
  REQUIRE(!state.listings.contains(folderAt("/other")));
  // And one that came twice.
  apply(state, FolderListed{folderAt("/logs"), FolderListing{{file("z.log")}}});
  REQUIRE(shown(state).size() == 5U);
}

TEST_CASE(
    "A listing past the limit keeps the first entries and counts the rest") {
  ExplorerState state = started();
  apply(state, FolderChosen{fs::path("/big")});
  FolderListing listing;
  for (size_t i = 0U; i < EXPLORER_ENTRY_LIMIT + 5U; ++i) {
    listing.entries.push_back(file(std::to_string(1000000U + i)));
  }
  apply(state, FolderListed{folderAt("/big"), listing});
  const auto rows = ExplorerRows::of(state);
  REQUIRE(rows.size() == EXPLORER_ENTRY_LIMIT + 2U);
  REQUIRE(rows.back().kind == EXPLORER_ROW_MORE);
  REQUIRE(rows.back().hidden == 5U);
}

TEST_CASE("A failed listing is shown in place of the folder's content") {
  ExplorerState state = started();
  apply(state, FolderChosen{fs::path("/gone")});
  apply(state, FolderListed{folderAt("/gone"),
                            std::unexpected(base::Error{
                                base::ERROR_CODE_NOT_FOUND, "gone"})});
  const auto rows = ExplorerRows::of(state);
  REQUIRE(rows.size() == 2U);
  REQUIRE(rows.back().kind == EXPLORER_ROW_FAILED);
  REQUIRE(testsupport::Required::of(rows.back().error).message == "gone");
}

TEST_CASE("A folder is listed when first opened, and not again") {
  ExplorerState state = opened();
  const auto first = apply(state, FolderToggled{folderAt("/logs/2026-12")});
  REQUIRE(find<FolderListWanted>(first) != nullptr);
  apply(state, FolderListed{folderAt("/logs/2026-12"),
                            FolderListing{{file("x.log")}}});
  REQUIRE(shown(state).size() == 6U);
  apply(state, FolderToggled{folderAt("/logs/2026-12")});  // closed
  REQUIRE(shown(state).size() == 5U);
  REQUIRE(
      apply(state, FolderToggled{folderAt("/logs/2026-12")}).empty());  // kept
  REQUIRE(shown(state).size() == 6U);
  // A file, or something unknown, does not open.
  REQUIRE(apply(state, FolderToggled{folderAt("/logs/a.log")}).empty());
  REQUIRE(apply(state, FolderToggled{folderAt("/nowhere")}).empty());
}

TEST_CASE("Refreshing lists a folder again") {
  ExplorerState state = opened();
  const auto out = apply(state, Refreshed{folderAt("/logs")});
  REQUIRE(find<FolderListWanted>(out) != nullptr);
  REQUIRE(ExplorerRows::of(state).front().loading);
  apply(state,
        FolderListed{folderAt("/logs"), FolderListing{{file("new.log")}}});
  REQUIRE(shown(state) == Names{"/logs", "-new.log"});
}

TEST_CASE("Ticking a file, and ticking it again") {
  ExplorerState state = opened();
  apply(state, FileTicked{fileAt("/logs/a.log")});
  REQUIRE(state.ticked.contains(fileAt("/logs/a.log")));
  apply(state, FileTicked{fileAt("/logs/a.log")});
  REQUIRE(state.ticked.empty());
  // Only a file that is listed can be ticked.
  apply(state, FileTicked{fileAt("/logs/nothing.log")});
  REQUIRE(state.ticked.empty());
}

TEST_CASE(
    "Ticking a folder ticks the files listed under it, then unticks them") {
  ExplorerState state = deeper();
  apply(state, FolderTicked{folderAt("/logs")});
  REQUIRE(state.ticked.size() == 4U);
  REQUIRE(ExplorerRows::of(state).front().ticked);
  apply(state, FileTicked{fileAt("/logs/a.log")});
  REQUIRE(!ExplorerRows::of(state).front().ticked);
  apply(state, FolderTicked{folderAt("/logs")});  // some were not: all are
  REQUIRE(state.ticked.size() == 4U);
  apply(state, FolderTicked{folderAt("/logs")});
  REQUIRE(state.ticked.empty());
}

TEST_CASE("A folder that is not listed ticks nothing") {
  ExplorerState state = opened();
  apply(state, FolderTicked{folderAt("/logs/2026-12")});
  REQUIRE(state.ticked.empty());
}

TEST_CASE("Opening sends the ticked files and clears the ticks") {
  ExplorerState state = deeper();
  REQUIRE(apply(state, OpenPressed{}).empty());
  apply(state, FileTicked{fileAt("/logs/b.log")});
  apply(state, FileTicked{fileAt("/logs/2026-12/x.log")});
  const auto out = apply(state, OpenPressed{});
  const auto* const wanted = find<ExplorerOpenWanted>(out);
  REQUIRE(wanted != nullptr);
  REQUIRE(wanted->files.size() == 2U);
  REQUIRE(state.ticked.empty());
}

TEST_CASE("A file double-clicked opens alone, and a folder does not") {
  ExplorerState state = opened();
  apply(state, FileTicked{fileAt("/logs/b.log")});
  const auto out = apply(state, FileOpened{fileAt("/logs/a.log")});
  const auto* const wanted = find<ExplorerOpenWanted>(out);
  REQUIRE(wanted != nullptr);
  REQUIRE(wanted->files == std::vector<ports::FileRef>{fileAt("/logs/a.log")});
  REQUIRE(state.ticked.size() == 1U);
  REQUIRE(apply(state, FileOpened{fileAt("/logs/2026-12")}).empty());
}

TEST_CASE("A file gone from a folder is no longer ticked") {
  ExplorerState state = opened();
  apply(state, FileTicked{fileAt("/logs/a.log")});
  apply(state, FileTicked{fileAt("/logs/b.log")});
  apply(state, Refreshed{folderAt("/logs")});
  apply(state, FolderListed{folderAt("/logs"), FolderListing{{file("b.log")}}});
  REQUIRE(state.ticked == std::set<ports::FileRef>{fileAt("/logs/b.log")});
}

TEST_CASE("Closing a root forgets all under it") {
  ExplorerState state = deeper();
  apply(state, FolderTicked{folderAt("/logs")});
  apply(state, RootRemoved{folderAt("/logs")});
  REQUIRE(state.roots.empty());
  REQUIRE(state.listings.empty());
  REQUIRE(state.expanded.empty());
  REQUIRE(state.ticked.empty());
  REQUIRE(ExplorerRows::of(state).empty());
}

TEST_CASE("The folder of earlier streams is the first root, and stays") {
  ExplorerState state;
  apply(state, ExplorerStarted{{captures(), disk()}});
  apply(state, FolderChosen{fs::path("/logs")});
  REQUIRE(state.roots.size() == 2U);
  const auto rows = ExplorerRows::of(state);
  REQUIRE(rows.front().name == fs::path("past-streaming-data"));
  REQUIRE(rows.front().permanent);
  REQUIRE(!rows.back().permanent);
  apply(state, RootRemoved{folderAt("/app/temp-live-run")});
  REQUIRE(state.roots.size() == 2U);
  // Opened, it is listed.
  const auto out = apply(state, FolderToggled{folderAt("/app/temp-live-run")});
  REQUIRE(find<FolderListWanted>(out) != nullptr);
  // Choosing the same folder from the disk adds no second root.
  REQUIRE(apply(state, FolderChosen{fs::path("/app/temp-live-run")}).empty());
  REQUIRE(state.roots.size() == 2U);
}

TEST_CASE("One path in two volumes is two files, ticked apart") {
  ExplorerState state;
  apply(state, ExplorerStarted{{captures(), disk()}});
  apply(state, FolderChosen{fs::path("/app")});
  apply(state, FolderListed{{ports::VOLUME_ID_FILES, "/app"},
                            FolderListing{{folder("temp-live-run")}}});
  // The same folder, seen through the disk and through the captures.
  const FolderRef onDisk{ports::VOLUME_ID_FILES, "/app/temp-live-run"};
  const FolderRef captured{ports::VOLUME_ID_CAPTURES, "/app/temp-live-run"};
  apply(state, FolderToggled{onDisk});
  apply(state, FolderListed{onDisk, FolderListing{{file("c1.log")}}});
  apply(state, FolderToggled{captured});
  apply(state, FolderListed{captured, FolderListing{{file("c1.log")}}});

  apply(state,
        FileTicked{{ports::VOLUME_ID_CAPTURES, "/app/temp-live-run/c1.log"}});
  REQUIRE(state.ticked.size() == 1U);
  REQUIRE(ExplorerRows::deletable(state));
  apply(state,
        FileTicked{{ports::VOLUME_ID_FILES, "/app/temp-live-run/c1.log"}});
  REQUIRE(state.ticked.size() == 2U);
  // Files of two volumes are neither saved nor deleted.
  REQUIRE_FALSE(ExplorerRows::deletable(state));
  REQUIRE_FALSE(ExplorerRows::savable(state));
  // A file in use is in use in both trees.
  apply(state, ExplorerBusyChanged{{"/app/temp-live-run/c1.log"}, {}});
  REQUIRE(state.ticked.empty());
}

TEST_CASE("A volume that deletes no caches offers no button for them") {
  ExplorerState state;
  VolumeSpec files = host();
  apply(state, ExplorerStarted{{files}});
  apply(state, FolderToggled{folderAt("android-logs")});
  apply(state, FolderListed{folderAt("android-logs"),
                            FolderListing{{folder(".iv_cache")}}});
  REQUIRE_FALSE(ExplorerRows::of(state)[1].deletable);
  apply(state, CacheDeletePressed{folderAt("android-logs/.iv_cache")});
  REQUIRE_FALSE(state.deleting);
}

TEST_CASE("Only a folder of caches can be deleted, and only after asking") {
  ExplorerState state = opened();
  apply(state, CacheDeletePressed{folderAt("/logs/2026-12")});
  REQUIRE(!state.deleting);
  apply(state, CacheDeletePressed{folderAt("/logs/a.log")});
  REQUIRE(!state.deleting);
  REQUIRE(ExplorerRows::of(state)[1].deletable);
  REQUIRE(!ExplorerRows::of(state)[2].deletable);

  apply(state, CacheDeletePressed{folderAt("/logs/.iv_cache")});
  REQUIRE(state.deleting.has_value());
  // Nothing is asked of the host before the user agrees.
  apply(state, CacheDeleteCancelled{});
  REQUIRE(!state.deleting);
  REQUIRE(apply(state, CacheDeleteConfirmed{}).empty());

  apply(state, CacheDeletePressed{folderAt("/logs/.iv_cache")});
  const auto out = apply(state, CacheDeleteConfirmed{});
  const auto* const wanted = find<CacheDeleteWanted>(out);
  REQUIRE(wanted != nullptr);
  REQUIRE(wanted->folder == folderAt("/logs/.iv_cache"));
  // Once under way, it cannot be cancelled or asked again.
  apply(state, CacheDeleteCancelled{});
  REQUIRE(state.deleting.has_value());
  REQUIRE(apply(state, CacheDeleteConfirmed{}).empty());
}

TEST_CASE("A deleted folder of caches goes, and its folder is listed again") {
  ExplorerState state = opened();
  apply(state, CacheDeletePressed{folderAt("/logs/.iv_cache")});
  apply(state, CacheDeleteConfirmed{});
  const auto out =
      apply(state, CacheDeleted{folderAt("/logs/.iv_cache"), std::nullopt});
  const auto* const wanted = find<FolderListWanted>(out);
  REQUIRE(wanted != nullptr);
  REQUIRE(wanted->folder == folderAt("/logs"));
  REQUIRE(!state.deleting);
  REQUIRE(!state.problem);
  apply(state, FolderListed{folderAt("/logs"), FolderListing{{file("a.log")}}});
  REQUIRE(shown(state) == Names{"/logs", "-a.log"});
}

TEST_CASE("A folder of caches that cannot be deleted stays, with the reason") {
  ExplorerState state = opened();
  apply(state, CacheDeletePressed{folderAt("/logs/.iv_cache")});
  apply(state, CacheDeleteConfirmed{});
  const auto out =
      apply(state, CacheDeleted{folderAt("/logs/.iv_cache"),
                                base::Error{base::ERROR_CODE_IO, "in use"}});
  REQUIRE(out.empty());
  REQUIRE(!state.deleting);
  REQUIRE(testsupport::Required::of(state.problem).message == "in use");
  REQUIRE(shown(state).size() == 5U);
  apply(state, ExplorerProblemDismissed{});
  REQUIRE(!state.problem);
}

TEST_CASE("A reply about a deletion nobody asked for is ignored") {
  ExplorerState state = opened();
  apply(state, CacheDeleted{folderAt("/logs/.iv_cache"), std::nullopt});
  REQUIRE(shown(state).size() == 5U);
}

TEST_CASE("Delete is possible only for ticked captures, and nothing else") {
  ExplorerState state = withCaptures();
  REQUIRE(!ExplorerRows::deletable(state));  // nothing ticked
  apply(state, DeletePressed{});
  REQUIRE(!state.deletingCaptures);

  apply(state, FileTicked{fileAt("/app/temp-live-run/c1.log")});
  REQUIRE(ExplorerRows::deletable(state));
  // One file of another folder among them is enough to forbid it.
  apply(state, FileTicked{fileAt("/logs/a.log")});
  REQUIRE(!ExplorerRows::deletable(state));
  apply(state, DeletePressed{});
  REQUIRE(!state.deletingCaptures);
  apply(state, FileTicked{fileAt("/logs/a.log")});
  REQUIRE(ExplorerRows::deletable(state));
}

TEST_CASE(
    "Delete is not possible where there is no folder of earlier streams") {
  ExplorerState state = opened();
  apply(state, FileTicked{fileAt("/logs/a.log")});
  REQUIRE(!ExplorerRows::deletable(state));
}

TEST_CASE("Delete asks first, and asks nothing of the host until confirmed") {
  ExplorerState state = withCaptures();
  apply(state, FolderTicked{folderAt("/app/temp-live-run")});  // all of them
  REQUIRE(apply(state, DeletePressed{}).empty());
  REQUIRE(state.deletingCaptures.has_value());
  REQUIRE(
      testsupport::Required::of(state.deletingCaptures).files.paths.size() ==
      3U);
  REQUIRE(testsupport::Required::of(state.deletingCaptures).bytes == 60U);

  apply(state, CapturesDeleteCancelled{});
  REQUIRE(!state.deletingCaptures);
  REQUIRE(state.ticked.size() == 3U);  // the ticks stay
  REQUIRE(apply(state, CapturesDeleteConfirmed{}).empty());

  apply(state, DeletePressed{});
  const auto out = apply(state, CapturesDeleteConfirmed{});
  const auto* const wanted = find<CapturesDeleteWanted>(out);
  REQUIRE(wanted != nullptr);
  REQUIRE(wanted->files.paths.size() == 3U);
  // Once under way, it cannot be cancelled or asked again.
  apply(state, CapturesDeleteCancelled{});
  REQUIRE(state.deletingCaptures.has_value());
  REQUIRE(apply(state, CapturesDeleteConfirmed{}).empty());
  apply(state, DeletePressed{});
  REQUIRE(testsupport::Required::of(state.deletingCaptures).started);
}

TEST_CASE("Deleted captures leave the ticks, and the folder is listed again") {
  ExplorerState state = withCaptures();
  apply(state, FileTicked{fileAt("/app/temp-live-run/c1.log")});
  apply(state, FileTicked{fileAt("/app/temp-live-run/c2.log")});
  apply(state, DeletePressed{});
  apply(state, CapturesDeleteConfirmed{});
  CaptureDeleteResult result;
  result.removed = {"/app/temp-live-run/c1.log", "/app/temp-live-run/c2.log"};
  const auto out = apply(state, CapturesDeleted{result});
  const auto* const wanted = find<FolderListWanted>(out);
  REQUIRE(wanted != nullptr);
  REQUIRE(wanted->folder == folderAt("/app/temp-live-run"));
  REQUIRE(!state.deletingCaptures);
  REQUIRE(state.ticked.empty());
  REQUIRE(!state.problem);
  apply(state, FolderListed{folderAt("/app/temp-live-run"),
                            FolderListing{{file("c3.log", 30U)}}});
  REQUIRE(shown(state).size() == 4U);  // root, c3, /logs, a.log
}

TEST_CASE("Captures that were kept, or could not be deleted, are said") {
  ExplorerState state = withCaptures();
  apply(state, FileTicked{fileAt("/app/temp-live-run/c1.log")});
  apply(state, FileTicked{fileAt("/app/temp-live-run/c2.log")});
  apply(state, DeletePressed{});
  apply(state, CapturesDeleteConfirmed{});
  CaptureDeleteResult kept;
  kept.removed = {"/app/temp-live-run/c1.log"};
  kept.kept = 1U;
  apply(state, CapturesDeleted{kept});
  REQUIRE(testsupport::Required::of(state.problem).message ==
          "1 kept: in use by another window.");
  // The file that stayed is still ticked, to try again.
  REQUIRE(state.ticked ==
          std::set<ports::FileRef>{fileAt("/app/temp-live-run/c2.log")});

  apply(state, DeletePressed{});
  apply(state, CapturesDeleteConfirmed{});
  CaptureDeleteResult failed;
  failed.error = base::Error{base::ERROR_CODE_IO, "disk error"};
  apply(state, CapturesDeleted{failed});
  REQUIRE(testsupport::Required::of(state.problem).message == "disk error");
  REQUIRE(!state.deletingCaptures);
}

TEST_CASE("A reply about captures nobody asked to delete is ignored") {
  ExplorerState state = withCaptures();
  apply(state, FileTicked{fileAt("/app/temp-live-run/c1.log")});
  CaptureDeleteResult result;
  result.removed = {"/app/temp-live-run/c1.log"};
  REQUIRE(apply(state, CapturesDeleted{result}).empty());
  REQUIRE(state.ticked.size() == 1U);
}

TEST_CASE("A file in use cannot be ticked, and ticking a folder skips it") {
  ExplorerState state = withCaptures();
  apply(state, ExplorerBusyChanged{{"/app/temp-live-run/c2.log"}, {}});
  apply(state, FileTicked{fileAt("/app/temp-live-run/c2.log")});
  REQUIRE(state.ticked.empty());
  apply(state, FolderTicked{folderAt("/app/temp-live-run")});
  REQUIRE(state.ticked ==
          std::set<ports::FileRef>{fileAt("/app/temp-live-run/c1.log"),
                                   fileAt("/app/temp-live-run/c3.log")});
  // The folder counts as ticked when all it can offer is.
  REQUIRE(ExplorerRows::of(state).front().ticked);
  bool busyShown = false;
  for (const ExplorerRow& row : ExplorerRows::of(state)) {
    busyShown = busyShown || (row.busy && row.name == fs::path("c2.log"));
  }
  REQUIRE(busyShown);
}

TEST_CASE("A file that becomes in use is no longer ticked") {
  ExplorerState state = withCaptures();
  apply(state, FolderTicked{folderAt("/app/temp-live-run")});
  apply(state, ExplorerBusyChanged{{"/app/temp-live-run/c1.log"}, {}});
  REQUIRE(state.ticked.size() == 2U);
  apply(state, ExplorerBusyChanged{{}, {}});
  REQUIRE(state.busy.empty());
  REQUIRE(state.ticked.size() == 2U);  // not ticked again by itself
}

TEST_CASE("A question about captures drops those that become in use") {
  ExplorerState state = withCaptures();
  apply(state, FolderTicked{folderAt("/app/temp-live-run")});
  apply(state, DeletePressed{});
  apply(state, ExplorerBusyChanged{{"/app/temp-live-run/c3.log"}, {}});
  REQUIRE(
      testsupport::Required::of(state.deletingCaptures).files.paths.size() ==
      2U);
  REQUIRE(testsupport::Required::of(state.deletingCaptures).bytes == 30U);
  // All of them in use: nothing is left to ask about.
  apply(state, ExplorerBusyChanged{
                   {"/app/temp-live-run/c1.log", "/app/temp-live-run/c2.log",
                    "/app/temp-live-run/c3.log"},
                   {}});
  REQUIRE(!state.deletingCaptures);
  // Once confirmed it goes on as it was asked.
  state = withCaptures();
  apply(state, FileTicked{fileAt("/app/temp-live-run/c1.log")});
  apply(state, DeletePressed{});
  apply(state, CapturesDeleteConfirmed{});
  apply(state, ExplorerBusyChanged{{"/app/temp-live-run/c1.log"}, {}});
  REQUIRE(state.deletingCaptures.has_value());
}

TEST_CASE("Only one deletion is asked about at a time") {
  ExplorerState state = withCaptures();
  apply(state, FolderChosen{fs::path("/other")});
  apply(state,
        FolderListed{folderAt("/other"), FolderListing{{folder(".iv_cache")}}});
  apply(state, FileTicked{fileAt("/app/temp-live-run/c1.log")});
  apply(state, DeletePressed{});
  apply(state, CacheDeletePressed{folderAt("/other/.iv_cache")});
  REQUIRE(!state.deleting);
  apply(state, CapturesDeleteCancelled{});
  apply(state, CacheDeletePressed{folderAt("/other/.iv_cache")});
  REQUIRE(state.deleting.has_value());
  apply(state, DeletePressed{});
  REQUIRE(!state.deletingCaptures);
}

TEST_CASE("Saving sends the ticked captures by name, then by folder") {
  ExplorerState state = withCaptures();
  // Two folders, as a root of earlier streams does not have: names that repeat
  // are told apart by their folder.
  REQUIRE(apply(state, SaveTickedPressed{}).empty());  // nothing ticked
  apply(state, FileTicked{fileAt("/app/temp-live-run/c3.log")});
  apply(state, FileTicked{fileAt("/app/temp-live-run/c1.log")});
  const auto out = apply(state, SaveTickedPressed{});
  const auto* const wanted = find<ExplorerSaveWanted>(out);
  REQUIRE(wanted != nullptr);
  REQUIRE(wanted->files.paths ==
          std::vector<fs::path>{"/app/temp-live-run/c1.log",
                                "/app/temp-live-run/c3.log"});
  // Saving changes nothing here: the ticks stay.
  REQUIRE(state.ticked.size() == 2U);
}

TEST_CASE("Saving is for past streaming data only") {
  ExplorerState state = withCaptures();
  REQUIRE(ExplorerRows::savable(state) == false);
  apply(state, FileTicked{fileAt("/app/temp-live-run/c1.log")});
  REQUIRE(ExplorerRows::savable(state));
  // A file of another folder among them forbids it.
  apply(state, FileTicked{fileAt("/logs/a.log")});
  REQUIRE_FALSE(ExplorerRows::savable(state));
  REQUIRE(apply(state, SaveTickedPressed{}).empty());
  // And where there is no folder of earlier streams, nothing can be saved.
  ExplorerState plain = opened();
  apply(plain, FileTicked{fileAt("/logs/a.log")});
  REQUIRE_FALSE(ExplorerRows::savable(plain));
  REQUIRE(apply(plain, SaveTickedPressed{}).empty());
}

TEST_CASE("A capture the log shows can be ticked, saved and deleted") {
  ExplorerState state = withCaptures();
  apply(state, ExplorerBusyChanged{{}, {"/app/temp-live-run/c2.log"}});
  // Not in use, so it can be ticked, and the folder's tick takes it too.
  apply(state, FolderTicked{folderAt("/app/temp-live-run")});
  REQUIRE(state.ticked.size() == 3U);
  REQUIRE(ExplorerRows::savable(state));
  REQUIRE(find<ExplorerSaveWanted>(apply(state, SaveTickedPressed{})) !=
          nullptr);
  REQUIRE(ExplorerRows::deletable(state));
  apply(state, DeletePressed{});
  REQUIRE(state.deletingCaptures.has_value());
  REQUIRE(
      testsupport::Required::of(state.deletingCaptures).files.paths.size() ==
      3U);
}

// A host's files: a root named by the ticket, whose files are named as the
// engine opens them.
ExplorerState withHostFiles() {
  ExplorerState state;
  apply(state, ExplorerStarted{{host()}});
  apply(state, FolderToggled{folderAt("android-logs")});
  apply(state,
        FolderListed{folderAt("android-logs"),
                     FolderListing{{file("log01", 10U), file("log02", 20U),
                                    folder("sub")}}});
  apply(state, FolderToggled{folderAt("android-logs/sub")});
  apply(state, FolderListed{folderAt("android-logs/sub"),
                            FolderListing{{file("log03", 30U)}}});
  return state;
}

TEST_CASE("The host's files are a root that stays, by the ticket's name") {
  ExplorerState state = withHostFiles();
  REQUIRE(state.roots == std::vector<FolderRef>{folderAt("android-logs")});
  const auto rows = ExplorerRows::of(state);
  REQUIRE(rows[0].root);
  REQUIRE(rows[0].permanent);
  REQUIRE(rows[0].name == "android-logs");
  // Closing it does nothing.
  apply(state, RootRemoved{folderAt("android-logs")});
  REQUIRE(state.roots.size() == 1U);
}

TEST_CASE("Ticked files of the host open by the names the engine knows") {
  ExplorerState state = withHostFiles();
  apply(state, FolderTicked{folderAt("android-logs")});
  REQUIRE(state.ticked ==
          std::set<ports::FileRef>{fileAt("android-logs/log01"),
                                   fileAt("android-logs/log02"),
                                   fileAt("android-logs/sub/log03")});
  const auto out = apply(state, OpenPressed{});
  const auto* const wanted = find<ExplorerOpenWanted>(out);
  REQUIRE(wanted != nullptr);
  REQUIRE(wanted->files.size() == 3U);
}

TEST_CASE("The host's files can be saved, in file-name order, not deleted") {
  ExplorerState state = withHostFiles();
  REQUIRE_FALSE(ExplorerRows::savable(state));  // nothing ticked
  apply(state, FileTicked{fileAt("android-logs/sub/log03")});
  apply(state, FileTicked{fileAt("android-logs/log02")});
  apply(state, FileTicked{fileAt("android-logs/log01")});
  REQUIRE(ExplorerRows::savable(state));
  REQUIRE_FALSE(ExplorerRows::deletable(state));
  const auto out = apply(state, SaveTickedPressed{});
  const auto* const wanted = find<ExplorerSaveWanted>(out);
  REQUIRE(wanted != nullptr);
  REQUIRE(wanted->files.paths ==
          std::vector<fs::path>{"android-logs/log01", "android-logs/log02",
                                "android-logs/sub/log03"});
  // And a delete asks nothing.
  apply(state, DeletePressed{});
  REQUIRE_FALSE(state.deletingCaptures);
}

TEST_CASE(
    "Files of the host and of the folder of captures are not saved "
    "together") {
  ExplorerState state;
  apply(state, ExplorerStarted{{host(), captures(), disk()}});
  apply(state, FolderToggled{folderAt("/app/temp-live-run")});
  apply(state, FolderListed{folderAt("/app/temp-live-run"),
                            FolderListing{{file("c1.log", 10U)}}});
  apply(state, FolderToggled{folderAt("android-logs")});
  apply(state, FolderListed{folderAt("android-logs"),
                            FolderListing{{file("log01", 10U)}}});
  apply(state, FileTicked{fileAt("/app/temp-live-run/c1.log")});
  REQUIRE(ExplorerRows::savable(state));
  REQUIRE(ExplorerRows::deletable(state));
  apply(state, FileTicked{fileAt("android-logs/log01")});
  REQUIRE_FALSE(ExplorerRows::savable(state));
  REQUIRE_FALSE(ExplorerRows::deletable(state));
  apply(state, FileTicked{fileAt("/app/temp-live-run/c1.log")});
  REQUIRE(ExplorerRows::savable(state));
  REQUIRE_FALSE(ExplorerRows::deletable(state));
}

// Two sources with the same names, and a folder with ticks.
ExplorerState withSources() {
  ExplorerState state;
  apply(state, ExplorerStarted{{captures(), disk()}});
  apply(state, FolderChosen{fs::path("/logs")});
  apply(state, FolderListed{folderAt("/logs"), FolderListing{{file("a.log")}}});
  const std::vector<ports::FileRef> remote{{ports::VOLUME_ID_HOST, "t/b.log"},
                                           {ports::VOLUME_ID_HOST, "t/a.log"}};
  const std::vector<ports::FileRef> temp{
      {ports::VOLUME_ID_TEMP, "temp/p/1/b.log"}};
  apply(state, SourcesListed{{{1U, "T-1", remote, true},
                              {2U, "T-1", remote, false},
                              {3U, "T-3", temp, true}}});
  return state;
}

TEST_CASE("Explorer: sources are roots after the one that stays") {
  ExplorerState state = withSources();
  const auto names = [&state] {
    std::vector<std::string> all;
    for (const ExplorerRow& row : ExplorerRows::of(state)) {
      all.push_back(row.name.generic_string());
    }
    return all;
  };
  CHECK(names() == std::vector<std::string>{
                       "past-streaming-data", "T-1", "b.log", "a.log", "T-1",
                       "b.log", "a.log", "T-3", "b.log", "/logs", "a.log"});
  const auto rows = ExplorerRows::of(state);
  CHECK(rows.at(1).source == 1U);
  CHECK_FALSE(rows.at(1).download);
  CHECK(rows.at(7).download);
  CHECK(rows.at(3).index == 1U);

  apply(state, SourceToggled{1U});
  apply(state, SourceTicked{2U});
  // What stays keeps how it was, and a new one starts open.
  const SourceEntry first = state.sources.at(0).entry;
  const SourceEntry second = state.sources.at(1).entry;
  apply(state, SourcesListed{{first, second, {9U, "new", first.files, true}}});
  CHECK(state.sources.size() == 3U);
  CHECK_FALSE(state.sources.at(0).expanded);
  CHECK(state.sources.at(1).ticked.size() == 2U);
  CHECK(state.sources.at(2).expanded);
}

TEST_CASE("Explorer: ticks of one source alone open and save") {
  ExplorerState state = withSources();
  apply(state, SourceTicked{1U});
  CHECK(ExplorerRows::openable(state));
  CHECK(ExplorerRows::savable(state));
  CHECK_FALSE(ExplorerRows::deletable(state));
  const auto saved = apply(state, SaveTickedPressed{});
  const auto* const save = find<SourceSaveWanted>(saved);
  REQUIRE(save != nullptr);
  CHECK(save->files.source == 1U);
  CHECK(save->files.files == state.sources.at(0).entry.files);

  SECTION("in the order of the source") {
    apply(state, SourceTicked{1U});
    CHECK(ExplorerRows::tickCount(state) == 0U);
    apply(state, SourceFileTicked{{1U, 1U}});
    apply(state, SourceFileTicked{{1U, 0U}});
    apply(state, SourceFileTicked{{1U, 2U}});  // no such file
    const auto opened = apply(state, OpenPressed{});
    const auto* const open = find<SourceOpenWanted>(opened);
    REQUIRE(open != nullptr);
    CHECK(open->files.files == state.sources.at(0).entry.files);
    CHECK(ExplorerRows::tickCount(state) == 0U);
  }
  SECTION("not with another source") {
    apply(state, SourceFileTicked{{2U, 0U}});
  }
  SECTION("not with a file of a folder") {
    apply(state, FileTicked{fileAt("/logs/a.log")});
  }
  if (ExplorerRows::tickCount(state) > 0U) {
    CHECK_FALSE(ExplorerRows::openable(state));
    CHECK_FALSE(ExplorerRows::savable(state));
    CHECK(apply(state, OpenPressed{}).empty());
    CHECK(apply(state, SaveTickedPressed{}).empty());
  }
}

TEST_CASE("Explorer: a source that does not save opens only") {
  ExplorerState state = withSources();
  apply(state, SourceFileTicked{{2U, 0U}});
  CHECK(ExplorerRows::openable(state));
  CHECK_FALSE(ExplorerRows::savable(state));
  const auto opened = apply(state, SourceFileOpened{{2U, 1U}});
  const auto* const open = find<SourceOpenWanted>(opened);
  REQUIRE(open != nullptr);
  REQUIRE(open->files.files.size() == 1U);
  CHECK(open->files.files.front().path == "t/a.log");
}

TEST_CASE("Explorer: a download goes after a question, another source now") {
  ExplorerState state = withSources();
  const auto gone = apply(state, SourceRemovePressed{1U});
  REQUIRE(find<SourceRemoveWanted>(gone) != nullptr);
  CHECK(find<SourceRemoveWanted>(gone)->source == 1U);

  CHECK(apply(state, SourceRemovePressed{3U}).empty());
  CHECK(state.deletingSource == 3U);
  SECTION("yes") {
    const auto out = apply(state, SourceDeleteConfirmed{});
    REQUIRE(find<SourceRemoveWanted>(out) != nullptr);
    CHECK(find<SourceRemoveWanted>(out)->source == 3U);
    CHECK(apply(state, SourceDeleteConfirmed{}).empty());
  }
  SECTION("no") {
    apply(state, SourceDeleteCancelled{});
    CHECK(apply(state, SourceDeleteConfirmed{}).empty());
  }
  SECTION("the plugin removed it meanwhile") {
    apply(state, SourcesListed{});
    CHECK(apply(state, SourceDeleteConfirmed{}).empty());
  }
}

TEST_CASE("Explorer: folders dropped on the log become roots, once each") {
  ExplorerState state = opened();
  const auto outs =
      apply(state, FoldersDropped{{fs::path("/logs/"), fs::path("/more")}});
  CHECK(state.roots ==
        std::vector<FolderRef>{folderAt("/logs"), folderAt("/more")});
  // Only the new one is listed.
  REQUIRE(outs.size() == 1U);
  REQUIRE(find<FolderListWanted>(outs) != nullptr);
  CHECK(find<FolderListWanted>(outs)->folder == folderAt("/more"));
  CHECK_FALSE(state.problem);
}

TEST_CASE("Explorer: a dropped folder is refused where none can be opened") {
  ExplorerState state;
  apply(state, ExplorerStarted{{captures()}});
  const std::vector<FolderRef> roots = state.roots;
  CHECK(apply(state, FoldersDropped{{fs::path("logs")}}).empty());
  CHECK(state.roots == roots);
  CHECK(testsupport::Required::of(state.problem).message ==
        "Folders cannot be opened here. Drop the files in the folder instead.");
}

}  // namespace iv::logcat
