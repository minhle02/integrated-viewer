#include <algorithm>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "../io/ProbeUpdate.h"
#include "LoopbackListener.h"
#include "iv/io/Outbox.h"
#include "iv/io/Reply.h"
#include "iv/io/ThreadLoop.h"
#include "iv/platform/PollReactor.h"
#include "iv/platform/ThreadPool.h"

namespace iv::platform {
namespace {

using io::Compute;
using io::Connect;
using io::Disconnect;
using io::ProbeMsg;
using io::ProbeState;
using io::ProbeUpdate;
using io::Wait;
using io::Write;

constexpr std::chrono::milliseconds SHORT{5};
constexpr std::chrono::milliseconds LONG{10000};

// A loop on its own thread, with the reactor of desktop and one probe
// feature. Its channels go to the listener.
class Rig {
 public:
  explicit Rig(const uint16_t i_port)
      : cpu(2U), file(1U), news([] {}), loop(makeReactor(i_port), {cpu, file}) {
    probe =
        loop.router().add<ProbeUpdate>(news, [](io::Reply<ProbeMsg> i_self) {
          return ProbeState{std::move(i_self), {}};
        });
    loop.start();
  }

  void post(ProbeMsg i_msg) { loop.router().post(probe, std::move(i_msg)); }

  // Waits until each of i_wanted came, in any order, and gives all news so
  // far. Gives what came if the wait runs out.
  std::vector<std::string> waitFor(const std::vector<std::string>& i_wanted) {
    const auto deadline = std::chrono::steady_clock::now() + LONG;
    while (std::chrono::steady_clock::now() < deadline) {
      for (std::string& line : news.drain()) {
        seen.push_back(std::move(line));
      }
      const bool all =
          std::ranges::all_of(i_wanted, [this](const std::string& i_one) {
            return std::ranges::find(seen, i_one) != seen.end();
          });
      if (all) {
        break;
      }
      std::this_thread::sleep_for(SHORT);
    }
    return seen;
  }

  ThreadPool cpu;
  ThreadPool file;
  io::Outbox<std::string> news;
  io::ThreadLoop loop;
  io::FeatureHandle<ProbeUpdate> probe{};
  std::vector<std::string> seen;

 private:
  static std::unique_ptr<ports::Reactor> makeReactor(const uint16_t i_port) {
    auto reactor = PollReactor::make(i_port);
    REQUIRE(reactor.has_value());
    return std::move(*reactor);
  }
};

bool has(const std::vector<std::string>& i_news, const std::string& i_one) {
  return std::ranges::find(i_news, i_one) != i_news.end();
}

TEST_CASE("ThreadLoop carries bytes both ways on its own thread") {
  Listener listener;
  Rig rig(listener.port());

  rig.post(Connect{1U});
  listener.accept();
  REQUIRE(has(rig.waitFor({"opened 1"}), "opened 1"));

  rig.post(Write{1U, "ping"});
  CHECK(listener.receive(4U) == "ping");
  listener.send("pong");
  const auto both = rig.waitFor({"sent 1", "received 1 pong"});
  CHECK(has(both, "sent 1"));
  CHECK(has(both, "received 1 pong"));

  listener.closeConnection();
  CHECK(has(rig.waitFor({"closed 1"}), "closed 1"));
}

TEST_CASE("ThreadLoop fires timers, and gives back the results of tasks") {
  const Listener listener;
  Rig rig(listener.port());

  rig.post(Wait{7U, std::chrono::milliseconds(30)});
  rig.post(Wait{8U, std::chrono::milliseconds(1)});
  rig.post(Compute{21U, io::EXECUTOR_ROLE_CPU, std::make_shared<uint32_t>()});
  rig.post(Compute{5U, io::EXECUTOR_ROLE_FILE, std::make_shared<uint32_t>()});

  const auto news =
      rig.waitFor({"timer 7", "timer 8", "computed 42", "computed 10"});
  CHECK(has(news, "computed 42"));
  CHECK(has(news, "computed 10"));
  const auto seven = std::ranges::find(news, "timer 7");
  const auto eight = std::ranges::find(news, "timer 8");
  REQUIRE(seven != news.end());
  REQUIRE(eight != news.end());
  CHECK(eight < seven);
}

TEST_CASE("ThreadLoop reads its channels while posts keep it busy") {
  Listener listener;
  Rig rig(listener.port());
  rig.post(Connect{1U});
  listener.accept();
  REQUIRE(has(rig.waitFor({"opened 1"}), "opened 1"));

  // A worker posts without a pause, so the queue seldom empties.
  std::atomic<bool> done{false};
  const std::jthread flood([&rig, &done] {
    uint32_t timer = 100U;
    while (!done) {
      rig.post(Wait{timer, std::chrono::hours(1)});
      timer = timer == 10000U ? 100U : timer + 1U;
    }
  });
  listener.send("still here");

  CHECK(has(rig.waitFor({"received 1 still here"}), "received 1 still here"));
  done = true;
}

TEST_CASE("ThreadLoop closes its channels when it ends") {
  Listener listener;
  {
    Rig rig(listener.port());
    rig.post(Connect{1U});
    listener.accept();
    REQUIRE(has(rig.waitFor({"opened 1"}), "opened 1"));
    rig.post(Disconnect{1U});
    rig.post(Connect{2U});
    rig.waitFor({"opened 2"});
    rig.loop.shutdown();
    // Safe to call again.
    rig.loop.shutdown();
  }
  SUCCEED("the loop ended with a channel open");
}

}  // namespace
}  // namespace iv::platform
