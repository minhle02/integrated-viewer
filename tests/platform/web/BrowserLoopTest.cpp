#include <emscripten/proxying.h>
#include <emscripten/threading.h>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "../../io/ProbeUpdate.h"
#include "iv/io/Outbox.h"
#include "iv/io/Reply.h"
#include "iv/platform/BrowserLoop.h"
#include "iv/ports/Executor.h"

// In FakeAdbHost.js.
extern "C" {
void ivTestAddAdbHost(const uint32_t i_lines);
void ivTestRefuseAdb(const char* i_reason);
int32_t ivTestOpenAdbCount();
}

namespace iv::platform {
namespace {

using io::Connect;
using io::Disconnect;
using io::ProbeMsg;
using io::ProbeState;
using io::ProbeUpdate;
using io::Wait;
using io::Write;

constexpr std::chrono::milliseconds SHORT{10};
constexpr std::chrono::milliseconds LONG{10000};

// Runs each task at once, on the thread that posts it.
class InlineExecutor final : public ports::Executor {
 public:
  void post(std::unique_ptr<ports::Task> i_task) override { i_task->run(); }
};

// Runs i_work on the main thread, and waits for it to end.
void onMain(const std::function<void()>& i_work) {
  static emscripten::ProxyingQueue queue;
  REQUIRE(queue.proxySync(emscripten_main_runtime_thread_id(), i_work));
}

// A loop of the web with one probe feature. The test runs on a worker; the
// loop lives on the main thread.
class Rig {
 public:
  Rig() : news([] {}) {
    onMain([this] {
      loop = std::make_unique<BrowserLoop>(io::Executors{cpu, file});
      probe =
          loop->router().add<ProbeUpdate>(news, [](io::Reply<ProbeMsg> i_self) {
            return ProbeState{std::move(i_self), {}};
          });
      loop->start();
    });
  }
  Rig(const Rig&) = delete;
  Rig& operator=(const Rig&) = delete;
  Rig(Rig&&) = delete;
  Rig& operator=(Rig&&) = delete;
  ~Rig() { end(); }

  // Any thread.
  void post(ProbeMsg i_msg) { loop->router().post(probe, std::move(i_msg)); }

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

  void end() {
    if (loop) {
      onMain([this] { loop.reset(); });
    }
  }

  InlineExecutor cpu;
  InlineExecutor file;
  io::Outbox<std::string> news;
  std::unique_ptr<BrowserLoop> loop;
  io::FeatureHandle<ProbeUpdate> probe{};
  std::vector<std::string> seen;
};

bool has(const std::vector<std::string>& i_news, const std::string& i_one) {
  return std::ranges::find(i_news, i_one) != i_news.end();
}

// The connections are closed by the main thread, in its own time.
bool allClose() {
  const auto deadline = std::chrono::steady_clock::now() + LONG;
  while (ivTestOpenAdbCount() != 0 &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(SHORT);
  }
  return ivTestOpenAdbCount() == 0;
}

TEST_CASE("BrowserLoop carries bytes both ways through the page's host") {
  ivTestAddAdbHost(0U);
  Rig rig;

  rig.post(Connect{1U});
  CHECK(has(rig.waitFor({"opened 1"}), "opened 1"));

  rig.post(Write{1U, "echo:hello"});
  const auto both = rig.waitFor({"sent 1", "received 1 hello"});
  CHECK(has(both, "sent 1"));
  CHECK(has(both, "received 1 hello"));

  // The other side ends: a close with no error.
  rig.post(Write{1U, "end"});
  CHECK(has(rig.waitFor({"closed 1"}), "closed 1"));
  CHECK(allClose());
}

TEST_CASE("BrowserLoop tells why the page's host refused a channel") {
  ivTestAddAdbHost(0U);
  ivTestRefuseAdb("no device is plugged in");
  Rig rig;

  rig.post(Connect{2U});

  const std::string closed = "closed 2 no device is plugged in";
  CHECK(has(rig.waitFor({closed}), closed));
}

TEST_CASE("BrowserLoop tells of a lost channel with an error") {
  ivTestAddAdbHost(0U);
  Rig rig;
  rig.post(Connect{3U});
  REQUIRE(has(rig.waitFor({"opened 3"}), "opened 3"));

  rig.post(Write{3U, "break"});

  const std::string closed = "closed 3 the connection to the host was lost";
  CHECK(has(rig.waitFor({closed}), closed));
  CHECK(allClose());
}

TEST_CASE("BrowserLoop fires the timers of its features") {
  Rig rig;

  rig.post(Wait{7U, std::chrono::milliseconds(30)});
  rig.post(Wait{8U, std::chrono::milliseconds(1)});

  const auto news = rig.waitFor({"timer 7", "timer 8"});
  REQUIRE(news.size() == 2U);
  CHECK(news[0] == "timer 8");
  CHECK(news[1] == "timer 7");
}

TEST_CASE("BrowserLoop closes a channel that its feature closes") {
  ivTestAddAdbHost(0U);
  Rig rig;
  rig.post(Connect{4U});
  REQUIRE(has(rig.waitFor({"opened 4"}), "opened 4"));

  rig.post(Disconnect{4U});

  CHECK(allClose());
  // Its feature closed it: no event of it comes.
  rig.post(Wait{9U, std::chrono::milliseconds(1)});
  CHECK_FALSE(has(rig.waitFor({"timer 9"}), "closed 4"));
}

TEST_CASE("BrowserLoop closes its channels when it ends") {
  ivTestAddAdbHost(0U);
  Rig rig;
  rig.post(Connect{5U});
  rig.post(Connect{6U});
  REQUIRE(rig.waitFor({"opened 5", "opened 6"}).size() == 2U);

  rig.end();

  CHECK(allClose());
}

TEST_CASE("BrowserLoop takes many posts from a worker") {
  Rig rig;
  constexpr uint32_t COUNT = 2000U;

  for (uint32_t index = 0U; index < COUNT; ++index) {
    rig.post(Wait{index, std::chrono::milliseconds(0)});
  }

  const auto news = rig.waitFor({"timer " + std::to_string(COUNT - 1U)});
  CHECK(news.size() == COUNT);
}

}  // namespace
}  // namespace iv::platform
