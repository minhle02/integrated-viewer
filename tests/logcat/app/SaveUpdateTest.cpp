#include <catch2/catch_test_macros.hpp>
#include <filesystem>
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

SaveState available() {
  SaveState state;
  apply(state, SaveAvailable{true});
  return state;
}

}  // namespace

TEST_CASE("Nothing is saved where saving is not available") {
  SaveState state;
  REQUIRE(apply(state, SavePressed{{"/a/x.log"}}).empty());
  REQUIRE(is<SaveIdle>(state));
}

TEST_CASE("Nothing is saved of no files") {
  SaveState state = available();
  REQUIRE(apply(state, SavePressed{{}}).empty());
  REQUIRE(is<SaveIdle>(state));
}

TEST_CASE("One file is asked about under its own name") {
  SaveState state = available();
  const auto out = apply(state, SavePressed{{"/cap/logcat-1.log"}});
  const auto* const choose = only<SaveChooseWanted>(out);
  REQUIRE(choose != nullptr);
  REQUIRE(choose->suggestedName == "logcat-1.log");
  REQUIRE(is<SaveChoosing>(state));
}

TEST_CASE("Several files are asked about under a name for them all") {
  SaveState state = available();
  const auto out = apply(state, SavePressed{{"/a/x.log", "/a/y.log"}});
  const auto* const choose = only<SaveChooseWanted>(out);
  REQUIRE(choose != nullptr);
  REQUIRE(choose->suggestedName == "combined.log");
}

TEST_CASE("A name chosen is written to, in the order the files were given") {
  SaveState state = available();
  apply(state, SavePressed{{"/a/y.log", "/b/x.log"}});
  const auto out =
      apply(state, SaveDestinationChosen{fs::path("/out/all.log")});
  const auto* const write = only<SaveWriteWanted>(out);
  REQUIRE(write != nullptr);
  REQUIRE(write->destination == fs::path("/out/all.log"));
  REQUIRE(write->sources == std::vector<fs::path>{"/a/y.log", "/b/x.log"});
  REQUIRE(is<SaveWriting>(state));
}

TEST_CASE("A choice given up saves nothing") {
  SaveState state = available();
  apply(state, SavePressed{{"/a/x.log"}});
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
  apply(state, SavePressed{{"/a/x.log"}});
  apply(state, SaveDestinationChosen{fs::path("/out/x.log")});
  apply(state, SaveFinished{12345U});
  const auto* const saved = std::get_if<SaveSaved>(&state.phase);
  REQUIRE(saved != nullptr);
  REQUIRE(saved->bytes == 12345U);
  REQUIRE(saved->destination == fs::path("/out/x.log"));

  apply(state, SavePressed{{"/a/x.log"}});
  apply(state, SaveDestinationChosen{fs::path("/out/x.log")});
  apply(state, SaveFinished{std::unexpected(
                   base::Error{base::ERROR_CODE_IO, "disk full"})});
  const auto* const failed = std::get_if<SaveFailed>(&state.phase);
  REQUIRE(failed != nullptr);
  REQUIRE(failed->error.message == "disk full");
}

TEST_CASE("One save at a time") {
  SaveState state = available();
  apply(state, SavePressed{{"/a/x.log"}});
  REQUIRE(SaveUpdate::isBusy(state));
  REQUIRE(apply(state, SavePressed{{"/a/y.log"}}).empty());
  apply(state, SaveDestinationChosen{fs::path("/out/x.log")});
  REQUIRE(SaveUpdate::isBusy(state));
  REQUIRE(apply(state, SavePressed{{"/a/y.log"}}).empty());
  // And the note of one that is under way is not dismissed.
  apply(state, SaveDismissed{});
  REQUIRE(is<SaveWriting>(state));
  apply(state, SaveFinished{1U});
  REQUIRE_FALSE(SaveUpdate::isBusy(state));
}

TEST_CASE("The note goes when dismissed") {
  SaveState state = available();
  apply(state, SavePressed{{"/a/x.log"}});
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

}  // namespace iv::logcat
