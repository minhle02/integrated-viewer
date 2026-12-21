#include <catch2/catch_test_macros.hpp>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "CaptureVolume.h"

namespace iv::apps {
namespace {

// A store of one file, which can be told to fail its listing.
class OneFileStore final : public ports::TempFileStore {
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
    if (broken) {
      return std::unexpected(base::Error{base::ERROR_CODE_IO, "broken"});
    }
    return std::vector<ports::StoredFile>{{"a.log", 7U, {}}};
  }
  std::expected<ports::RemoveOutcome, base::Error> remove(
      const std::filesystem::path&) override {
    return ports::REMOVE_OUTCOME_REMOVED;
  }
  std::expected<void, base::Error> removeOlderThan(
      const std::chrono::system_clock::time_point) override {
    return {};
  }
  std::expected<bool, base::Error> isWritten(const ports::FileRef&) override {
    return false;
  }

  bool broken = false;
};

// Keeps the tasks until they are asked to run.
class HeldExecutor final : public ports::Executor {
 public:
  void post(std::unique_ptr<ports::Task> i_task) override {
    tasks.push_back(std::move(i_task));
  }
  void runAll() {
    for (auto& task : std::exchange(tasks, {})) {
      task->run();
    }
  }

  std::vector<std::unique_ptr<ports::Task>> tasks;
};

// What an answer brought, which must have come.
template <class T>
const T& answered(const std::optional<T>& i_answer) {
  if (!i_answer) {
    throw std::logic_error("no answer");
  }
  return *i_answer;
}

// A store, its volume, and the answers that wait for the window.
class Fixture {
 public:
  OneFileStore store;
  HeldExecutor pool;
  std::vector<WindowTask::Answer> posted;
  logcat::VolumeOps ops =
      CaptureVolume::ops(store, pool, [this](WindowTask::Answer i_answer) {
        posted.push_back(std::move(i_answer));
      });

  // Runs the work, then what it hands to the window.
  void settle() {
    pool.runAll();
    for (const WindowTask::Answer& answer : std::exchange(posted, {})) {
      answer();
    }
  }
};

TEST_CASE("CaptureVolume lists the store's files, off the window's thread") {
  Fixture fixture;
  std::optional<std::expected<logcat::FolderListing, base::Error>> listing;
  fixture.ops.list("captures",
                   [&listing](auto i_listing) { listing = i_listing; });
  CHECK_FALSE(listing);

  fixture.settle();
  const auto& files = answered(listing);
  REQUIRE(files.has_value());
  REQUIRE(files->entries.size() == 1U);
  CHECK(files->entries[0].name == "a.log");
  CHECK(files->entries[0].size == 7U);
  CHECK_FALSE(files->entries[0].folder);
}

TEST_CASE("CaptureVolume says why the store cannot be listed") {
  Fixture fixture;
  fixture.store.broken = true;
  std::optional<std::expected<logcat::FolderListing, base::Error>> listing;
  fixture.ops.list("captures",
                   [&listing](auto i_listing) { listing = i_listing; });
  fixture.settle();
  CHECK_FALSE(answered(listing).has_value());
}

TEST_CASE("CaptureVolume deletes files, and has no other way to change them") {
  Fixture fixture;
  std::optional<logcat::CaptureDeleteResult> result;
  fixture.ops.removeFiles({"captures/a.log"}, [&result](auto i_result) {
    result = std::move(i_result);
  });
  fixture.settle();
  CHECK(answered(result).removed.size() == 1U);
  CHECK_FALSE(fixture.ops.removeCaches);
  CHECK_FALSE(fixture.ops.save);
}

}  // namespace
}  // namespace iv::apps
