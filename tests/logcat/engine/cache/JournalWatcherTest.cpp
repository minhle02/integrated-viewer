#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <exception>
#include <memory>
#include <utility>
#include <variant>
#include <vector>

#include "../ManualExecutor.h"
#include "Handler.h"
#include "LiveInput.h"
#include "Looper.h"
#include "cache/JournalWatcher.h"
#include "iv/base/Error.h"
#include "iv/ports/CacheStore.h"

namespace iv::logcat {
namespace {

// A cache with no journal yet. Its writer holds the lock unless it is gone.
class SilentFolder final : public ports::CacheFolder {
 public:
  explicit SilentFolder(const bool i_writerGone) : m_writerGone(i_writerGone) {}

  std::unique_ptr<ports::WriterLock> tryLock() override {
    if (!m_writerGone) {
      return nullptr;
    }
    return std::make_unique<ports::WriterLock>();
  }

  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> read(
      ports::CacheFile) override {
    return std::unexpected(base::Error{base::ERROR_CODE_NOT_FOUND, "none"});
  }

  std::expected<std::unique_ptr<ports::AppendFile>, base::Error> append(
      ports::CacheFile, uint64_t) override {
    return std::unexpected(base::Error{base::ERROR_CODE_IO, "read only"});
  }

 private:
  bool m_writerGone;
};

// Keeps the live input that reaches the looper.
class InputHandler final : public Handler {
 public:
  void handle(Message i_message) noexcept override {
    try {
      inputs.push_back(std::get<LiveInput>(std::move(i_message)));
    } catch (...) {
      std::terminate();
    }
  }

  std::vector<LiveInput> inputs;
};

constexpr uint64_t RUN = 7U;

TEST_CASE("JournalWatcher lends its caches to one task at a time") {
  const auto looper = std::make_shared<Looper>();
  ManualExecutor executor;
  InputHandler handler;
  auto watcher = std::make_unique<JournalWatcher>(looper, executor, RUN,
                                                  std::chrono::milliseconds(0));
  CHECK_FALSE(looper->nextDue());

  watcher->watch(0U, std::make_shared<SilentFolder>(false), JournalRead{});
  CHECK(looper->nextDue());
  REQUIRE(looper->loopOnce(handler));
  REQUIRE(std::holds_alternative<JournalPeriod>(handler.inputs.back()));
  CHECK(std::get<JournalPeriod>(handler.inputs.back()).run == RUN);

  watcher->period();
  REQUIRE(executor.waitingCount() == 1U);
  CHECK(executor.at(0U).priority() == ports::TASK_PRIORITY_LOW);
  // While the caches are on lease, no timer runs, even for a new cache.
  watcher->watch(1U, std::make_shared<SilentFolder>(true), JournalRead{});
  CHECK_FALSE(looper->nextDue());

  executor.run(0U);
  REQUIRE(looper->loopOnce(handler));
  JournalLooked first =
      std::get<JournalLooked>(std::move(handler.inputs.back()));
  CHECK(first.run == RUN);
  CHECK(first.watched.size() == 1U);  // the writer still holds it
  const std::vector<JournalNews> none = watcher->looked(std::move(first));
  CHECK(none.empty());
  CHECK(looper->nextDue());

  // Both caches go to the next task. The writer of the second is gone.
  REQUIRE(looper->loopOnce(handler));
  watcher->period();
  executor.run(0U);
  REQUIRE(looper->loopOnce(handler));
  JournalLooked second =
      std::get<JournalLooked>(std::move(handler.inputs.back()));
  REQUIRE(second.watched.size() == 1U);
  CHECK(second.watched.front().file == 0U);
  const std::vector<JournalNews> news = watcher->looked(std::move(second));
  REQUIRE(news.size() == 1U);
  REQUIRE(std::holds_alternative<WriterGone>(news.front()));
  CHECK(std::get<WriterGone>(news.front()).file == 1U);
  CHECK(std::get<WriterGone>(news.front()).lock != nullptr);

  // Its timer goes with it.
  CHECK(looper->nextDue());
  watcher.reset();
  CHECK_FALSE(looper->nextDue());
}

TEST_CASE("JournalWatcher gives no task a period with nothing to follow") {
  const auto looper = std::make_shared<Looper>();
  ManualExecutor executor;
  JournalWatcher watcher(looper, executor, RUN, std::chrono::milliseconds(0));

  watcher.period();

  CHECK(executor.waitingCount() == 0U);
  CHECK_FALSE(looper->nextDue());
}

}  // namespace
}  // namespace iv::logcat
