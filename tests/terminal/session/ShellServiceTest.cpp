#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#include "FakeShellLink.h"
#include "iv/terminal/core/Feed.h"
#include "iv/terminal/session/ShellService.h"

namespace iv::terminal {
namespace {

constexpr auto LIMIT = std::chrono::milliseconds(3000);

ShellTimes fastTimes() {
  ShellTimes times;
  times.readPoll = std::chrono::milliseconds(5);
  times.write = std::chrono::milliseconds(100);
  times.resizeGap = std::chrono::milliseconds(30);
  times.user = std::chrono::milliseconds(200);
  times.disconnect = std::chrono::milliseconds(20);
  times.back = std::chrono::milliseconds(60);
  times.backSlice = std::chrono::milliseconds(10);
  return times;
}

// A service with its fake link and its feed.
class Rig {
 public:
  explicit Rig(const size_t i_feedLimit = 1U << 20U)
      : feed(i_feedLimit),
        service(std::make_unique<ShellService>(
            link, feed, [this] { ++wakes; }, fastTimes())) {}

  // Collects events until one of them satisfies i_done, or the time is up.
  template <class Done>
  bool waitFor(const Done& i_done) {
    const auto deadline = std::chrono::steady_clock::now() + LIMIT;
    while (std::chrono::steady_clock::now() < deadline) {
      for (ShellEvent& event : service->drain()) {
        events.push_back(std::move(event));
      }
      for (const ShellEvent& event : events) {
        if (i_done(event)) {
          return true;
        }
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
  }

  template <class Event>
  bool waitForEvent() {
    return waitFor([](const ShellEvent& i_event) {
      return std::holds_alternative<Event>(i_event);
    });
  }

  template <class Event>
  const Event* find() const {
    for (const ShellEvent& event : events) {
      if (const auto* const found = std::get_if<Event>(&event)) {
        return found;
      }
    }
    return nullptr;
  }

  // What the feed holds, as text.
  std::string output() {
    std::string text;
    for (const Piece& piece : feed.take(1U << 20U)) {
      for (const std::byte byte : piece.bytes) {
        text.push_back(static_cast<char>(byte));
      }
    }
    return text;
  }

  FakeShellLink link;
  Feed feed;
  std::atomic<uint32_t> wakes = 0U;
  std::unique_ptr<ShellService> service;
  std::vector<ShellEvent> events;
};

ShellRequest request(const uint64_t i_ticket) {
  return {"R1", 100U, 30U, i_ticket};
}

}  // namespace

TEST_CASE(
    "ShellService: a start opens the shell and puts its output in the feed") {
  Rig rig;
  const auto shell = std::make_shared<FakeShell>();
  rig.link.nextShell(shell);
  rig.service->start(request(1U));
  REQUIRE(rig.waitForEvent<Started>());
  REQUIRE(rig.waitForEvent<UserKnown>());
  CHECK_FALSE(rig.find<UserKnown>()->isRoot);
  CHECK(rig.find<Started>()->ticket == 1U);
  const auto specs = rig.link.specs();
  REQUIRE(specs.size() == 1U);
  CHECK(specs[0].term == "xterm-256color");
  CHECK(specs[0].cols == 100U);
  CHECK(specs[0].rows == 30U);
  CHECK(rig.link.calls()[0] == "features R1");

  shell->output("generic:/ $ ");
  const auto deadline = std::chrono::steady_clock::now() + LIMIT;
  std::string text;
  while (text != "generic:/ $ " &&
         std::chrono::steady_clock::now() < deadline) {
    text += rig.output();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  CHECK(text == "generic:/ $ ");
  CHECK(rig.wakes.load() > 0U);
}

TEST_CASE("ShellService: root is told from the answer of id -u") {
  Rig rig;
  rig.link.userText = "0\n";
  rig.service->start(request(1U));
  REQUIRE(rig.waitForEvent<UserKnown>());
  CHECK(rig.find<UserKnown>()->isRoot);
  const auto calls = rig.link.calls();
  CHECK(std::ranges::find(calls, "run R1 id -u") != calls.end());
}

TEST_CASE("ShellService: a shell that exits ends with its code") {
  Rig rig;
  const auto shell = std::make_shared<FakeShell>();
  rig.link.nextShell(shell);
  rig.service->start(request(1U));
  REQUIRE(rig.waitForEvent<Started>());
  shell->output("bye\r\n");
  shell->exitWith(3U);
  REQUIRE(rig.waitForEvent<Ended>());
  const Ended* const ended = rig.find<Ended>();
  REQUIRE(ended->exitCode.has_value());
  CHECK(ended->exitCode.value_or(0U) == 3U);
  CHECK_FALSE(ended->error.has_value());
  CHECK(rig.output() == "bye\r\n");
}

TEST_CASE("ShellService: a device with no shell protocol 2 fails the start") {
  Rig rig;
  rig.link.featureList = {"cmd"};
  rig.service->start(request(1U));
  REQUIRE(rig.waitForEvent<Ended>());
  const Ended* const ended = rig.find<Ended>();
  REQUIRE(ended->error.has_value());
  CHECK(ended->error.value_or(base::Error{}).message ==
        "This device has no shell protocol 2 (Android 7 or later)");
  CHECK(rig.link.opened() == 0U);
  CHECK(rig.find<Started>() == nullptr);
}

TEST_CASE("ShellService: a device that cannot be reached fails the start") {
  Rig rig;
  rig.link.featuresError = base::Error{base::ERROR_CODE_IO, "device offline"};
  rig.service->start(request(1U));
  REQUIRE(rig.waitForEvent<Ended>());
  REQUIRE(rig.find<Ended>()->error.has_value());
  CHECK(rig.find<Ended>()->error.value_or(base::Error{}).message ==
        "device offline");
}

TEST_CASE("ShellService: a shell that cannot be opened fails the start") {
  Rig rig;
  rig.link.openError = base::Error{base::ERROR_CODE_IO, "closed"};
  rig.service->start(request(1U));
  REQUIRE(rig.waitForEvent<Ended>());
  CHECK(rig.find<Ended>()->error.value_or(base::Error{}).message == "closed");
}

TEST_CASE("ShellService: a connection that breaks ends with an error") {
  Rig rig;
  const auto shell = std::make_shared<FakeShell>();
  rig.link.nextShell(shell);
  rig.service->start(request(1U));
  REQUIRE(rig.waitForEvent<Started>());
  shell->breakConnection();
  REQUIRE(rig.waitForEvent<Ended>());
  const Ended* const ended = rig.find<Ended>();
  CHECK_FALSE(ended->exitCode.has_value());
  REQUIRE(ended->error.has_value());
  CHECK(ended->error.value_or(base::Error{}).message ==
        "The connection to the device ended");
}

TEST_CASE("ShellService: a stop ends the shell with no error") {
  Rig rig;
  const auto shell = std::make_shared<FakeShell>();
  rig.link.nextShell(shell);
  rig.service->start(request(1U));
  REQUIRE(rig.waitForEvent<Started>());
  rig.service->stop();
  REQUIRE(rig.waitForEvent<Ended>());
  CHECK_FALSE(rig.find<Ended>()->error.has_value());
  CHECK_FALSE(rig.find<Ended>()->exitCode.has_value());
  CHECK(shell->cancelled());
}

TEST_CASE(
    "ShellService: a stop during a start ends it, and the shell is closed") {
  Rig rig;
  const auto shell = std::make_shared<FakeShell>();
  rig.link.nextShell(shell);
  rig.link.holdOpen();
  rig.service->start(request(1U));
  // The reader is at openShell.
  const auto deadline = std::chrono::steady_clock::now() + LIMIT;
  while (rig.link.calls().size() < 2U &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  rig.service->stop();
  rig.link.open();
  REQUIRE(rig.waitForEvent<Ended>());
  CHECK_FALSE(rig.find<Ended>()->error.has_value());
  CHECK(shell->cancelled());
}

TEST_CASE(
    "ShellService: bytes and sizes reach the shell, and only the newest size") {
  Rig rig;
  const auto shell = std::make_shared<FakeShell>();
  rig.link.nextShell(shell);
  rig.service->start(request(1U));
  REQUIRE(rig.waitForEvent<Started>());
  rig.service->write("ls");
  rig.service->write("\r");
  rig.service->resize(101U, 31U);
  rig.service->resize(102U, 32U);
  rig.service->resize(103U, 33U);
  const auto deadline = std::chrono::steady_clock::now() + LIMIT;
  while ((shell->written() != "ls\r" || shell->sizes().empty() ||
          shell->sizes().back().first != 103U) &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  CHECK(shell->written() == "ls\r");
  const auto sizes = shell->sizes();
  REQUIRE_FALSE(sizes.empty());
  CHECK(sizes.back().first == 103U);
  CHECK(sizes.back().second == 33U);
  const auto times = shell->sizeTimes();
  for (size_t index = 1U; index < times.size(); ++index) {
    CHECK(times[index] - times[index - 1U] >= std::chrono::milliseconds(25));
  }
}

TEST_CASE(
    "ShellService: a new start ends the old shell, and its output is dropped") {
  Rig rig;
  const auto first = std::make_shared<FakeShell>();
  const auto second = std::make_shared<FakeShell>();
  rig.link.nextShell(first);
  rig.link.nextShell(second);
  rig.service->start(request(1U));
  REQUIRE(rig.waitForEvent<Started>());
  // As the app does: the feed is cleared before the start.
  rig.feed.reset(2U);
  rig.service->start(request(2U));
  REQUIRE(rig.waitFor([](const ShellEvent& i_event) {
    const auto* const started = std::get_if<Started>(&i_event);
    return started != nullptr && started->ticket == 2U;
  }));
  second->output("two");
  const auto deadline = std::chrono::steady_clock::now() + LIMIT;
  std::string text;
  while (text != "two" && std::chrono::steady_clock::now() < deadline) {
    text += rig.output();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  CHECK(text == "two");
  CHECK(first->cancelled());
  bool endedFirst = false;
  for (const ShellEvent& event : rig.events) {
    if (const auto* const ended = std::get_if<Ended>(&event)) {
      endedFirst = endedFirst || ended->ticket == 1U;
    }
  }
  CHECK(endedFirst);
}

TEST_CASE(
    "ShellService: Root restarts the daemon and tells when the device is "
    "back") {
  Rig rig;
  rig.service->restartAdbd("R1", ports::ADBD_USER_ROOT, 7U);
  REQUIRE(rig.waitForEvent<AdbdBack>());
  const AdbdAnswer* const answer = rig.find<AdbdAnswer>();
  REQUIRE(answer != nullptr);
  CHECK(answer->ticket == 7U);
  CHECK(answer->restarting);
  CHECK(answer->text == "restarting adbd as root");
  CHECK_FALSE(rig.find<AdbdBack>()->error.has_value());
  const auto calls = rig.link.calls();
  REQUIRE(calls.size() == 3U);
  CHECK(calls[0] == "root R1");
  CHECK(calls[1] == "waitForDisconnect R1");
  CHECK(calls[2] == "waitForDevice R1");
}

TEST_CASE("ShellService: Unroot asks for unroot") {
  Rig rig;
  rig.link.adbdAnswers = {"restarting adbd as non root"};
  rig.service->restartAdbd("R1", ports::ADBD_USER_SHELL, 7U);
  REQUIRE(rig.waitForEvent<AdbdBack>());
  CHECK(rig.link.calls()[0] == "unroot R1");
}

TEST_CASE("ShellService: an answer that is not a restart ends it there") {
  for (const std::string text :
       {"adbd is already running as root",
        "adbd cannot run as root in production builds"}) {
    Rig rig;
    rig.link.adbdAnswers = {text};
    rig.service->restartAdbd("R1", ports::ADBD_USER_ROOT, 7U);
    REQUIRE(rig.waitForEvent<AdbdAnswer>());
    CHECK_FALSE(rig.find<AdbdAnswer>()->restarting);
    CHECK(rig.find<AdbdAnswer>()->text == text);
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    for (ShellEvent& event : rig.service->drain()) {
      rig.events.push_back(std::move(event));
    }
    CHECK(rig.find<AdbdBack>() == nullptr);
    CHECK(rig.link.calls().size() == 1U);
  }
}

TEST_CASE("ShellService: a restart that fails is reported") {
  Rig rig;
  rig.link.adbdError = base::Error{base::ERROR_CODE_IO, "no device"};
  rig.service->restartAdbd("R1", ports::ADBD_USER_ROOT, 7U);
  REQUIRE(rig.waitForEvent<AdbdBack>());
  REQUIRE(rig.find<AdbdBack>()->error.has_value());
  CHECK(rig.find<AdbdBack>()->error.value_or(base::Error{}).message ==
        "no device");
}

TEST_CASE("ShellService: a device that does not come back is reported") {
  Rig rig;
  rig.link.deviceAnswer = false;
  rig.service->restartAdbd("R1", ports::ADBD_USER_ROOT, 7U);
  REQUIRE(rig.waitForEvent<AdbdBack>());
  REQUIRE(rig.find<AdbdBack>()->error.has_value());
}

TEST_CASE("ShellService: a daemon that did not go away is waited for at once") {
  Rig rig;
  rig.link.disconnectAnswer = false;
  rig.service->restartAdbd("R1", ports::ADBD_USER_ROOT, 7U);
  REQUIRE(rig.waitForEvent<AdbdBack>());
  CHECK_FALSE(rig.find<AdbdBack>()->error.has_value());
}

TEST_CASE(
    "ShellService: the end of the service does not wait for a full feed") {
  auto rig = std::make_unique<Rig>(8U);
  const auto shell = std::make_shared<FakeShell>();
  rig->link.nextShell(shell);
  rig->service->start(request(1U));
  REQUIRE(rig->waitForEvent<Started>());
  for (uint32_t count = 0U; count < 10U; ++count) {
    shell->output("0123456789");
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(30));
  rig.reset();  // would hang if the reader still waited for room
  SUCCEED();
}

}  // namespace iv::terminal
