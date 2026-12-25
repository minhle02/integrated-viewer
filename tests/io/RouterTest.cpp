#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "FakeReactor.h"
#include "ProbeUpdate.h"
#include "iv/base/Error.h"
#include "iv/base/Looper.h"
#include "iv/io/Envelope.h"
#include "iv/io/Outbox.h"
#include "iv/io/Router.h"
#include "iv/ports/Executor.h"

namespace iv::io {
namespace {

using std::chrono::milliseconds;

// Runs each task at once, on the thread that posts it.
class InlineExecutor final : public ports::Executor {
 public:
  void post(std::unique_ptr<ports::Task> i_task) override {
    ++posted;
    i_task->run();
  }
  uint32_t posted = 0U;
};

// Keeps each task until the test runs it.
class HeldExecutor final : public ports::Executor {
 public:
  void post(std::unique_ptr<ports::Task> i_task) override {
    tasks.push_back(std::move(i_task));
  }
  std::vector<std::unique_ptr<ports::Task>> tasks;
};

// A loop with one probe feature.
class Rig {
 public:
  Rig()
      : router(looper, reactor, Executors{cpu, file}),
        news([this] { ++wakes; }),
        probe(router.add<ProbeUpdate>(news, [](Reply<ProbeMsg> i_self) {
          return ProbeState{std::move(i_self), {}};
        })) {}

  // Handles all that waits, and gives the news.
  std::vector<std::string> run() {
    while (looper.loopOnce(router)) {
    }
    return news.drain();
  }

  void post(ProbeMsg i_msg) { router.post(probe, std::move(i_msg)); }

  base::Looper<Envelope> looper;
  FakeReactor reactor;
  InlineExecutor cpu;
  InlineExecutor file;
  Router router;
  uint32_t wakes = 0U;
  Outbox<std::string> news;
  FeatureHandle<ProbeUpdate> probe;
};

ports::Received received(const ports::ChannelKey i_key,
                         const std::string& i_text) {
  return ports::Received{i_key, FakeReactor::bytes(i_text)};
}

TEST_CASE("Router gives messages to the feature, and does its effects") {
  Rig rig;
  rig.post(Connect{3U});
  CHECK(rig.run().empty());
  REQUIRE(rig.reactor.opened.size() == 1U);
  const ports::ChannelKey key = rig.reactor.opened.front();
  CHECK(key.owner == rig.probe.id);
  CHECK(rig.router.openChannels() == 1U);

  rig.reactor.emit(ports::Opened{key});
  CHECK(rig.run() == std::vector<std::string>{"opened 3"});

  rig.post(Write{3U, "abc"});
  rig.post(Pause{3U});
  rig.run();
  REQUIRE(rig.reactor.sent.size() == 1U);
  CHECK(rig.reactor.sent.front().first.local == key.local);
  CHECK(FakeReactor::text(rig.reactor.sent.front().second) == "abc");
  CHECK(rig.reactor.paused.size() == 1U);
  CHECK(rig.reactor.resumed.size() == 1U);

  rig.reactor.emit(received(key, "xyz"));
  rig.reactor.emit(ports::Sent{key});
  CHECK(rig.run() == std::vector<std::string>{"received 3 xyz", "sent 3"});
  CHECK(rig.wakes == 2U);  // once for each drain
}

TEST_CASE("Router drops events of a channel closed since, even if open again") {
  Rig rig;
  rig.post(Connect{1U});
  rig.run();
  const ports::ChannelKey first = rig.reactor.opened.at(0U);
  rig.reactor.emit(received(first, "late"));  // waits in the queue

  rig.post(Disconnect{1U});
  rig.post(Connect{1U});
  // The bytes came before the close, so they still reach the feature.
  CHECK(rig.run() == std::vector<std::string>{"received 1 late"});
  REQUIRE(rig.reactor.closed.size() == 1U);
  CHECK(rig.reactor.closed.front().local == first.local);
  const ports::ChannelKey second = rig.reactor.opened.at(1U);
  CHECK(second.local != first.local);

  rig.reactor.emit(received(first, "stale"));
  rig.reactor.emit(received(second, "fresh"));
  CHECK(rig.run() == std::vector<std::string>{"received 1 fresh"});
}

TEST_CASE("Router forgets a channel that the other end closed") {
  Rig rig;
  rig.post(Connect{2U});
  rig.run();
  const ports::ChannelKey key = rig.reactor.opened.front();

  rig.reactor.emit(ports::Closed{
      key, base::Error{base::ERROR_CODE_IO, "refused"}, std::nullopt});
  CHECK(rig.run() == std::vector<std::string>{"closed 2 refused"});
  CHECK(rig.router.openChannels() == 0U);

  rig.post(Write{2U, "lost"});
  rig.post(Disconnect{2U});
  rig.run();
  CHECK(rig.reactor.sent.empty());
  CHECK(rig.reactor.closed.empty());  // a close of what is closed is nothing
}

TEST_CASE("Router starts and cancels the timers of a feature") {
  Rig rig;
  rig.post(Wait{5U, milliseconds(0)});
  rig.post(Wait{6U, std::chrono::hours(1)});
  CHECK(rig.run() == std::vector<std::string>{"timer 5"});
  const auto due = rig.looper.nextDue();
  REQUIRE(due);

  // A timer started again goes from now. One cancelled does not fire.
  rig.post(Wait{7U, std::chrono::hours(2)});
  rig.post(Cancel{7U});
  rig.post(Wait{6U, std::chrono::hours(3)});
  CHECK(rig.run().empty());
  CHECK(rig.looper.nextDue() > due);
  rig.post(Cancel{6U});
  rig.run();
  CHECK_FALSE(rig.looper.nextDue());
}

TEST_CASE("Router gives tasks to their executor, and their result back") {
  Rig rig;
  const auto lease = std::make_shared<uint32_t>(9U);
  rig.post(Compute{21U, EXECUTOR_ROLE_CPU, lease});
  rig.post(Compute{4U, EXECUTOR_ROLE_FILE, nullptr});

  CHECK(rig.run() == std::vector<std::string>{"computed 42", "computed 8"});
  CHECK(rig.cpu.posted == 1U);
  CHECK(rig.file.posted == 1U);
  REQUIRE(rig.router.stateOf(rig.probe).leases.size() == 2U);
  CHECK(rig.router.stateOf(rig.probe).leases.front() == lease);
}

TEST_CASE("Router drops a result that comes after it is gone") {
  base::Looper<Envelope> looper;
  FakeReactor reactor;
  HeldExecutor cpu;
  HeldExecutor file;
  Outbox<std::string> news([] {});
  const auto lease = std::make_shared<uint32_t>(1U);
  {
    Router router(looper, reactor, Executors{cpu, file});
    const FeatureHandle<ProbeUpdate> probe =
        router.add<ProbeUpdate>(news, [](Reply<ProbeMsg> i_self) {
          return ProbeState{std::move(i_self), {}};
        });
    router.post(probe, Compute{1U, EXECUTOR_ROLE_CPU, lease});
    while (looper.loopOnce(router)) {
    }
    REQUIRE(cpu.tasks.size() == 1U);
  }
  CHECK(lease.use_count() == 2U);  // the task has it

  cpu.tasks.front()->run();

  CHECK(lease.use_count() == 1U);  // freed with the result that was dropped
}

TEST_CASE("Router keeps the features apart") {
  Rig rig;
  Outbox<std::string> otherNews([] {});
  const FeatureHandle<ProbeUpdate> other = rig.router.add<ProbeUpdate>(
      otherNews,
      [](Reply<ProbeMsg> i_self) { return ProbeState{std::move(i_self), {}}; });
  CHECK(other.id != rig.probe.id);
  rig.post(Connect{1U});
  rig.router.post(other, Connect{1U});
  rig.run();
  REQUIRE(rig.reactor.opened.size() == 2U);

  rig.reactor.emit(received(rig.reactor.opened.at(1U), "other"));
  rig.reactor.emit(received(rig.reactor.opened.at(0U), "probe"));
  CHECK(rig.run() == std::vector<std::string>{"received 1 probe"});
  CHECK(otherNews.drain() == std::vector<std::string>{"received 1 other"});
}

TEST_CASE("Router counts the steps that take longer than 4 ms") {
  Rig rig;
  rig.post(Spin{milliseconds(0)});
  rig.post(Spin{milliseconds(6)});

  rig.run();

  CHECK(rig.router.longSteps() == 1U);
}

TEST_CASE("Outbox wakes the app once for each drain") {
  uint32_t wakes = 0U;
  Outbox<uint32_t> outbox([&wakes] { ++wakes; });

  outbox.put(1U);
  outbox.put(2U);
  CHECK(wakes == 1U);
  CHECK(outbox.drain() == std::vector<uint32_t>{1U, 2U});
  CHECK(outbox.drain().empty());
  outbox.put(3U);

  CHECK(wakes == 2U);
}

}  // namespace
}  // namespace iv::io
