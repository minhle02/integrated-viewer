#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "CaptureDeletion.h"
#include "support/Required.h"

namespace iv::apps {
namespace {

// A store whose files answer as they are told, and that records what it was
// asked to remove.
class FakeStore final : public ports::TempFileStore {
 public:
  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const ports::FileRef&) override {
    return std::unexpected(base::Error{base::ERROR_CODE_NOT_FOUND, "none"});
  }
  std::expected<std::unique_ptr<ports::TempFile>, base::Error> create()
      override {
    return std::unexpected(base::Error{base::ERROR_CODE_IO, "none"});
  }
  std::expected<std::vector<ports::StoredFile>, base::Error> list() override {
    return std::vector<ports::StoredFile>{};
  }
  std::expected<void, base::Error> removeOlderThan(
      const std::chrono::system_clock::time_point) override {
    return {};
  }
  std::expected<bool, base::Error> isWritten(const ports::FileRef&) override {
    return false;
  }
  std::expected<ports::RemoveOutcome, base::Error> remove(
      const std::filesystem::path& i_path) override {
    asked.push_back(i_path);
    const auto found = answers.find(i_path.filename().string());
    if (found == answers.end()) {
      return std::unexpected(
          base::Error{base::ERROR_CODE_INVALID_ARGUMENT, "not ours"});
    }
    return found->second;
  }

  std::map<std::string, ports::RemoveOutcome> answers;
  std::vector<std::filesystem::path> asked;
};

}  // namespace

TEST_CASE("Captures removed or already gone are reported as removed") {
  FakeStore store;
  store.answers = {{"a.log", ports::REMOVE_OUTCOME_REMOVED},
                   {"b.log", ports::REMOVE_OUTCOME_GONE}};
  const auto result = CaptureDeletion::run(store, {"t/a.log", "t/b.log"});
  CHECK(result.removed.size() == 2U);
  CHECK(result.kept == 0U);
  CHECK_FALSE(result.error.has_value());
}

TEST_CASE("Captures held open are kept, and the others still go") {
  FakeStore store;
  store.answers = {{"a.log", ports::REMOVE_OUTCOME_IN_USE},
                   {"b.log", ports::REMOVE_OUTCOME_REMOVED},
                   {"c.log", ports::REMOVE_OUTCOME_IN_USE}};
  const auto result =
      CaptureDeletion::run(store, {"t/a.log", "t/b.log", "t/c.log"});
  REQUIRE(result.removed.size() == 1U);
  CHECK(result.removed.front() == std::filesystem::path("t/b.log"));
  CHECK(result.kept == 2U);
  CHECK(store.asked.size() == 3U);
}

TEST_CASE("A file the store refuses is the first error, and the others go on") {
  FakeStore store;
  store.answers = {{"b.log", ports::REMOVE_OUTCOME_REMOVED}};
  const auto result =
      CaptureDeletion::run(store, {"elsewhere/x.log", "t/b.log", "y.log"});
  REQUIRE(result.error.has_value());
  CHECK(testsupport::Required::of(result.error).code ==
        base::ERROR_CODE_INVALID_ARGUMENT);
  CHECK(result.removed.size() == 1U);
  CHECK(store.asked.size() == 3U);
}

}  // namespace iv::apps
