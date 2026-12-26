#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/app/files/FilesUpdate.h"
#include "iv/mvu/Compose.h"
#include "iv/ports/FileRefs.h"
#include "support/Required.h"

namespace iv::logcat {
namespace {

using Names = std::vector<std::string>;

std::vector<FilesOut> apply(FilesState& o_state, const FilesMsg& i_msg) {
  return mvu::Compose::child<FilesUpdate>(o_state, i_msg);
}

// Paths as text, which a failed check can print.
Names names(const std::vector<ports::FileRef>& i_files) {
  Names text;
  for (const ports::FileRef& file : i_files) {
    text.push_back(file.path.generic_string());
  }
  return text;
}

Names ordering(const FilesState& i_state) {
  return i_state.ordering ? names(*i_state.ordering) : Names{};
}

// Two files opened, and loading.
FilesState loading() {
  FilesState state;
  apply(state, FilesChosen{ports::FileRefs::of(ports::VOLUME_ID_FILES,
                                               {"a.log", "b.log"})});
  apply(state, FilesOpenPressed{});
  return state;
}

// The newest progress, failing the test if there is none.
LoadProgress progressOf(const FilesState& i_state) {
  if (!i_state.progress) {
    throw std::logic_error("no progress");
  }
  return *i_state.progress;
}

template <class Phase>
bool is(const FilesState& i_state) {
  return std::holds_alternative<Phase>(i_state.phase);
}

TEST_CASE("Browsing asks for the chooser and changes nothing") {
  FilesState state = loading();
  const auto out = apply(state, FilesBrowsePressed{});
  REQUIRE(out.size() == 1U);
  REQUIRE(std::holds_alternative<FilesBrowseWanted>(out.front()));
  REQUIRE(is<FilesLoading>(state));
  REQUIRE(!state.ordering.has_value());
}

TEST_CASE("Chosen files are sorted by name, whatever their folder") {
  FilesState state;
  apply(state, FilesChosen{ports::FileRefs::of(
                   ports::VOLUME_ID_FILES,
                   {"z/log2", "a/log3", "m/log10", "a/log2"})});
  REQUIRE(ordering(state) == Names{"m/log10", "a/log2", "z/log2", "a/log3"});
  // A choice given up keeps what was there.
  apply(state, FilesChosen{});
  REQUIRE(ordering(state).size() == 4U);
}

TEST_CASE("Files being put in order can be moved and left out") {
  FilesState state;
  apply(state, FilesChosen{ports::FileRefs::of(ports::VOLUME_ID_FILES,
                                               {"a", "b", "c"})});
  apply(state, FilesMoved{2U, FILE_STEP_UP});
  REQUIRE(ordering(state) == Names{"a", "c", "b"});
  apply(state, FilesMoved{0U, FILE_STEP_DOWN});
  REQUIRE(ordering(state) == Names{"c", "a", "b"});
  // Past either end, or no such file.
  apply(state, FilesMoved{0U, FILE_STEP_UP});
  apply(state, FilesMoved{2U, FILE_STEP_DOWN});
  apply(state, FilesMoved{9U, FILE_STEP_UP});
  apply(state, FilesRemoved{9U});
  REQUIRE(ordering(state) == Names{"c", "a", "b"});
  apply(state, FilesRemoved{1U});
  REQUIRE(ordering(state) == Names{"c", "b"});
  apply(state, FilesRemoved{0U});
  apply(state, FilesRemoved{0U});
  REQUIRE(!state.ordering.has_value());
}

TEST_CASE("Opening hands over the files in the order arranged") {
  FilesState state;
  REQUIRE(apply(state, FilesOpenPressed{}).empty());
  apply(state,
        FilesChosen{ports::FileRefs::of(ports::VOLUME_ID_FILES, {"a", "b"})});
  apply(state, FilesMoved{1U, FILE_STEP_UP});
  const auto out = apply(state, FilesOpenPressed{});

  REQUIRE(out.size() == 1U);
  const auto* const wanted = std::get_if<FilesOpenWanted>(&out.front());
  REQUIRE(wanted != nullptr);
  REQUIRE(names(wanted->files) == Names{"b", "a"});
  REQUIRE(names(state.open) == Names{"b", "a"});
  REQUIRE(!state.ordering.has_value());
  REQUIRE(is<FilesLoading>(state));
}

TEST_CASE("The load goes on while a new order is arranged, and given up") {
  FilesState state = loading();
  apply(state, FilesArrangePressed{});
  apply(state, FilesMoved{1U, FILE_STEP_UP});
  apply(state, FilesFinished{});
  REQUIRE(is<FilesLoaded>(state));
  REQUIRE(ordering(state) == Names{"b.log", "a.log"});
  apply(state, FilesCancelPressed{});
  REQUIRE(!state.ordering.has_value());
  REQUIRE(names(state.open) == Names{"a.log", "b.log"});
}

TEST_CASE("A load is followed to its end") {
  FilesState state = loading();
  LoadProgress progress;
  progress.lineCount = 40U;
  apply(state, FilesProgressed{progress});
  REQUIRE(progressOf(state).lineCount == 40U);
  apply(state, FilesFinished{});
  REQUIRE(is<FilesLoaded>(state));

  // Nothing more is taken in about a load that is over.
  progress.lineCount = 50U;
  apply(state, FilesProgressed{progress});
  REQUIRE(progressOf(state).lineCount == 40U);
}

TEST_CASE("A file that cannot be read is listed once, and the load goes on") {
  FilesState state = loading();
  apply(state, FilesErrored{1U, {base::ERROR_CODE_IO, "gone"}});
  apply(state, FilesErrored{1U, {base::ERROR_CODE_IO, "gone again"}});
  REQUIRE(state.problems.size() == 1U);
  REQUIRE(state.problems.front().file == 1U);
  REQUIRE(is<FilesLoading>(state));
}

TEST_CASE("An error without a file stops the load, until files are opened") {
  FilesState state = loading();
  apply(state, FilesErrored{std::nullopt, {base::ERROR_CODE_UNKNOWN, "no"}});
  REQUIRE(is<FilesFailed>(state));
  apply(state, FilesFinished{});
  REQUIRE(is<FilesFailed>(state));

  apply(state,
        FilesChosen{ports::FileRefs::of(ports::VOLUME_ID_FILES, {"c.log"})});
  apply(state, FilesOpenPressed{});
  REQUIRE(is<FilesLoading>(state));
  REQUIRE(state.problems.empty());
}

TEST_CASE("Closing forgets the files, and what is said about them later") {
  FilesState state = loading();
  apply(state, FilesErrored{0U, {base::ERROR_CODE_IO, "gone"}});
  const auto out = apply(state, FilesClosePressed{});
  REQUIRE(out.size() == 1U);
  REQUIRE(std::holds_alternative<FilesCloseWanted>(out.front()));
  REQUIRE(is<FilesClosed>(state));
  REQUIRE(state.open.empty());
  REQUIRE(state.problems.empty());

  apply(state, FilesErrored{0U, {base::ERROR_CODE_IO, "gone"}});
  apply(state, FilesFinished{});
  REQUIRE(state.problems.empty());
  REQUIRE(is<FilesClosed>(state));
  REQUIRE(apply(state, FilesClosePressed{}).empty());
}

TEST_CASE("Opening files checks their caches first, until the load begins") {
  FilesState state;
  apply(state,
        FilesChosen{ports::FileRefs::of(ports::VOLUME_ID_FILES, {"a", "b"})});
  apply(state, FilesOpenPressed{});
  REQUIRE(state.checking.has_value());
  CHECK(testsupport::Required::of(state.checking).fileIndex == 0U);
  CHECK(testsupport::Required::of(state.checking).fileCount == 2U);

  apply(state, FilesCheckProgressed{CacheChecking{1U, 1U, 2U}});
  REQUIRE(state.checking.has_value());
  CHECK(testsupport::Required::of(state.checking).fileIndex == 1U);

  apply(state, FilesChecked{});
  CHECK_FALSE(state.checking.has_value());
  CHECK(is<FilesLoading>(state));
  // Late news of the check does not bring it back.
  apply(state, FilesCheckProgressed{CacheChecking{1U, 1U, 2U}});
  CHECK_FALSE(state.checking.has_value());
}

TEST_CASE("The check ends with the load's first progress, or its end") {
  FilesState state;
  apply(state, FilesChosen{ports::FileRefs::of(ports::VOLUME_ID_FILES, {"a"})});
  apply(state, FilesOpenPressed{});
  apply(state, FilesProgressed{LoadProgress{1U, 0U, 1U, 10U, 100U, 1U}});
  CHECK_FALSE(state.checking.has_value());

  apply(state, FilesChosen{ports::FileRefs::of(ports::VOLUME_ID_FILES, {"a"})});
  apply(state, FilesOpenPressed{});
  apply(state, FilesFinished{});
  CHECK_FALSE(state.checking.has_value());
}

}  // namespace
}  // namespace iv::logcat
