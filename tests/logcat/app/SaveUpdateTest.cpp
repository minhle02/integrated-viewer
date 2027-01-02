#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/app/save/SaveUpdate.h"
#include "iv/mvu/Compose.h"

namespace iv::logcat {
namespace {

namespace fs = std::filesystem;

std::vector<SaveOut> apply(SaveState& o_state, const SaveMsg& i_msg) {
  return mvu::Compose::child<SaveUpdate>(o_state, i_msg);
}

template <class Out>
const Out* only(const std::vector<SaveOut>& i_outs) {
  return i_outs.size() == 1U ? std::get_if<Out>(&i_outs.front()) : nullptr;
}

template <class Phase>
bool is(const SaveState& i_state) {
  return std::holds_alternative<Phase>(i_state.phase);
}

VolumeSpec volume(const ports::VolumeId i_id, const SaveKind i_save) {
  VolumeSpec spec;
  spec.id = i_id;
  spec.save = i_save;
  return spec;
}

// The captures are saved to a file, the host's files as a download, and the
// others not at all.
SaveState available() {
  SaveState state;
  apply(state, SaveStarted{{
                   volume(ports::VOLUME_ID_CAPTURES, SAVE_KIND_FILE),
                   volume(ports::VOLUME_ID_HOST, SAVE_KIND_DOWNLOAD),
                   volume(ports::VOLUME_ID_FILES, SAVE_KIND_NONE),
               }});
  return state;
}

VolumeFiles captures(std::vector<fs::path> i_paths) {
  return {ports::VOLUME_ID_CAPTURES, std::move(i_paths)};
}

}  // namespace

TEST_CASE("Nothing is saved where saving is not available") {
  SaveState state;
  REQUIRE(apply(state, SavePressed{captures({"/a/x.log"})}).empty());
  REQUIRE(is<SaveIdle>(state));
}

TEST_CASE("Nothing is saved of a volume that does not save") {
  SaveState state = available();
  REQUIRE(apply(state, SavePressed{{ports::VOLUME_ID_FILES, {"/a/x.log"}}})
              .empty());
  REQUIRE(is<SaveIdle>(state));
}

TEST_CASE("A download is written at once, to its name alone") {
  SaveState state = available();
  const auto out = apply(
      state, SavePressed{{ports::VOLUME_ID_HOST, {"android-logs/log01"}}});
  const auto* const write = only<SaveWriteWanted>(out);
  REQUIRE(write != nullptr);
  REQUIRE(write->destination == fs::path("log01"));
  REQUIRE(is<SaveWriting>(state));
}

TEST_CASE("Nothing is saved of no files") {
  SaveState state = available();
  REQUIRE(apply(state, SavePressed{captures({})}).empty());
  REQUIRE(is<SaveIdle>(state));
}

TEST_CASE("One file is asked about under its own name") {
  SaveState state = available();
  const auto out = apply(state, SavePressed{captures({"/cap/logcat-1.log"})});
  const auto* const choose = only<SaveChooseWanted>(out);
  REQUIRE(choose != nullptr);
  REQUIRE(choose->suggestedName == "logcat-1.log");
  REQUIRE(is<SaveChoosing>(state));
}

TEST_CASE("Several files are asked about under a name for them all") {
  SaveState state = available();
  const auto out =
      apply(state, SavePressed{captures({"/a/x.log", "/a/y.log"})});
  const auto* const choose = only<SaveChooseWanted>(out);
  REQUIRE(choose != nullptr);
  REQUIRE(choose->suggestedName == "combined.log");
}

TEST_CASE("A name chosen is written to, in the order the files were given") {
  SaveState state = available();
  apply(state, SavePressed{captures({"/a/y.log", "/b/x.log"})});
  const auto out =
      apply(state, SaveDestinationChosen{fs::path("/out/all.log")});
  const auto* const write = only<SaveWriteWanted>(out);
  REQUIRE(write != nullptr);
  REQUIRE(write->destination == fs::path("/out/all.log"));
  REQUIRE(write->files == captures({"/a/y.log", "/b/x.log"}));
  REQUIRE(is<SaveWriting>(state));
}

TEST_CASE("A choice given up saves nothing") {
  SaveState state = available();
  apply(state, SavePressed{captures({"/a/x.log"})});
  REQUIRE(apply(state, SaveDestinationChosen{std::nullopt}).empty());
  REQUIRE(is<SaveIdle>(state));
}

TEST_CASE("A choice nobody asked for is ignored") {
  SaveState state = available();
  REQUIRE(apply(state, SaveDestinationChosen{fs::path("/x")}).empty());
  REQUIRE(is<SaveIdle>(state));
}

TEST_CASE("The bytes written, or why not, are kept") {
  SaveState state = available();
  apply(state, SavePressed{captures({"/a/x.log"})});
  apply(state, SaveDestinationChosen{fs::path("/out/x.log")});
  apply(state, SaveFinished{12345U});
  const auto* const saved = std::get_if<SaveSaved>(&state.phase);
  REQUIRE(saved != nullptr);
  REQUIRE(saved->bytes == 12345U);
  REQUIRE(saved->destination == fs::path("/out/x.log"));

  apply(state, SavePressed{captures({"/a/x.log"})});
  apply(state, SaveDestinationChosen{fs::path("/out/x.log")});
  apply(state, SaveFinished{std::unexpected(
                   base::Error{base::ERROR_CODE_IO, "disk full"})});
  const auto* const failed = std::get_if<SaveFailed>(&state.phase);
  REQUIRE(failed != nullptr);
  REQUIRE(failed->error.message == "disk full");
}

TEST_CASE("One save at a time") {
  SaveState state = available();
  apply(state, SavePressed{captures({"/a/x.log"})});
  REQUIRE(SaveUpdate::isBusy(state));
  REQUIRE(apply(state, SavePressed{captures({"/a/y.log"})}).empty());
  apply(state, SaveDestinationChosen{fs::path("/out/x.log")});
  REQUIRE(SaveUpdate::isBusy(state));
  REQUIRE(apply(state, SavePressed{captures({"/a/y.log"})}).empty());
  // And the note of one that is under way is not dismissed.
  apply(state, SaveDismissed{});
  REQUIRE(is<SaveWriting>(state));
  apply(state, SaveFinished{1U});
  REQUIRE_FALSE(SaveUpdate::isBusy(state));
}

TEST_CASE("The note goes when dismissed") {
  SaveState state = available();
  apply(state, SavePressed{captures({"/a/x.log"})});
  apply(state, SaveDestinationChosen{fs::path("/out/x.log")});
  apply(state, SaveFinished{1U});
  apply(state, SaveDismissed{});
  REQUIRE(is<SaveIdle>(state));
}

TEST_CASE("A result nobody waits for is ignored") {
  SaveState state = available();
  apply(state, SaveFinished{1U});
  REQUIRE(is<SaveIdle>(state));
}

TEST_CASE("SaveUpdate: a source saves its own log, one save at a time") {
  SaveState state;
  const SaveSourcePressed pressed{{4U, {{ports::VOLUME_ID_HOST, "a.log"}}}};
  const auto out = apply(state, pressed);
  const auto* const wanted = only<SaveSourceWanted>(out);
  REQUIRE(wanted != nullptr);
  CHECK(wanted->files.source == 4U);
  CHECK(wanted->files.files == pressed.files.files);
  CHECK(SaveUpdate::isSaving(state, 4U));
  CHECK_FALSE(SaveUpdate::isSaving(state, 5U));
  CHECK(SaveUpdate::isBusy(state));
  CHECK(apply(state, pressed).empty());

  apply(state, SourceSaveChanged{SourceSaving{0.25}});
  CHECK(std::get<SaveWriting>(state.phase).done == 0.25);
  apply(state, SourceSaveChanged{SourceSaving{}});
  CHECK_FALSE(std::get<SaveWriting>(state.phase).done);

  SECTION("saved") {
    apply(state, SourceSaveChanged{SourceSaved{"a.log"}});
    CHECK(std::get<SaveSaved>(state.phase).destination == "a.log");
  }
  SECTION("failed") {
    apply(state, SourceSaveChanged{
                     SourceNotSaved{{base::ERROR_CODE_UNKNOWN, "no access"}}});
    CHECK(std::get<SaveFailed>(state.phase).error.message == "no access");
  }
  SECTION("given up") {
    apply(state, SourceSaveChanged{SourceSaveCancelled{}});
    CHECK(is<SaveIdle>(state));
  }
  // What comes after the end changes nothing.
  const bool isIdle = is<SaveIdle>(state);
  apply(state, SourceSaveChanged{SourceSaving{0.5}});
  CHECK_FALSE(SaveUpdate::isBusy(state));
  CHECK(is<SaveIdle>(state) == isIdle);
}

}  // namespace iv::logcat
