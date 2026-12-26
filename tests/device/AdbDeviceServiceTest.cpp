#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../io/FakeReactor.h"
#include "iv/base/Looper.h"
#include "iv/device/AdbDeviceService.h"
#include "iv/device/DeviceWatchUpdate.h"
#include "iv/io/Envelope.h"
#include "iv/io/Router.h"
#include "iv/ports/Executor.h"
#include "iv/ports/ServerLauncher.h"

namespace iv::device {
namespace {

constexpr AdbTimes TIMES{std::chrono::milliseconds(1),
                         std::chrono::milliseconds(4),
                         std::chrono::milliseconds(2000)};

// The program that starts the server.
class FakeLauncher final : public ports::ServerLauncher {
 public:
  std::optional<ports::Process> startCommand() const override {
    ports::Process process;
    process.program = "adb";
    process.words = {"start-server"};
    return process;
  }
};

class Recorder final : public ports::DeviceListener {
 public:
  void devicesChanged(const ports::DeviceSnapshot& i_snapshot) override {
    snapshots.push_back(i_snapshot);
  }
  std::vector<ports::DeviceSnapshot> snapshots;
};

// Runs each task at once, on the thread that posts it.
class InlineExecutor final : public ports::Executor {
 public:
  void post(std::unique_ptr<ports::Task> i_task) override { i_task->run(); }
};

// The device loop, which the test runs by hand, and the service on it.
class Rig {
 public:
  explicit Rig(FakeLauncher& o_launcher)
      : router(looper, reactor, io::Executors{cpu, file}),
        service(router, o_launcher, TIMES) {}

  // Handles all that waits.
  void run() {
    while (looper.loopOnce(router)) {
    }
  }

  // The channel that the watch opened last.
  ports::ChannelKey channel() const {
    REQUIRE_FALSE(reactor.opened.empty());
    return reactor.opened.back();
  }

  void emit(ports::IoEvent i_event) {
    reactor.emit(std::move(i_event));
    run();
  }

  void received(const std::string& i_text) {
    emit(ports::Received{channel(), io::FakeReactor::bytes(i_text)});
  }

  base::Looper<io::Envelope> looper;
  io::FakeReactor reactor;
  InlineExecutor cpu;
  InlineExecutor file;
  io::Router router;
  AdbDeviceService service;
};

TEST_CASE("AdbDeviceService tells of the devices as they change") {
  FakeLauncher launcher;
  Rig rig(launcher);
  Recorder recorder;

  rig.service.watch(recorder);
  rig.run();
  REQUIRE(rig.reactor.opened.size() == 1U);
  // Not reached: a process starts the server, and the watch tries again.
  rig.emit(ports::Closed{rig.channel(),
                         base::Error{base::ERROR_CODE_IO, "connection refused"},
                         std::nullopt});
  REQUIRE(rig.reactor.opened.size() == 2U);
  const ports::ChannelKey start = rig.channel();
  CHECK(start.local == DeviceWatchUpdate::START_CHANNEL);
  const auto* const process =
      std::get_if<ports::Process>(&rig.reactor.endpoints.back());
  REQUIRE(process != nullptr);
  CHECK(process->words == std::vector<std::string>{"start-server"});
  rig.emit(ports::Closed{start, std::nullopt, 0});
  REQUIRE(rig.reactor.opened.size() == 3U);
  rig.emit(ports::Opened{rig.channel()});
  REQUIRE_FALSE(rig.reactor.sent.empty());
  CHECK(io::FakeReactor::text(rig.reactor.sent.back().second) ==
        "0012host:track-devices");
  CHECK(recorder.snapshots.empty());

  rig.received("OKAY0009a\tdevice\n");

  REQUIRE(recorder.snapshots.size() == 1U);
  REQUIRE(recorder.snapshots[0].devices.size() == 1U);
  CHECK(recorder.snapshots[0].devices[0].serial == "a");
  CHECK_FALSE(recorder.snapshots[0].error.has_value());

  // A listener that comes later is told what is known.
  Recorder later;
  rig.service.watch(later);
  REQUIRE(later.snapshots.size() == 1U);
  CHECK(later.snapshots[0].devices.size() == 1U);
  rig.service.unwatch(later);

  rig.received("0000");
  CHECK(recorder.snapshots.size() == 2U);
  CHECK(later.snapshots.size() == 1U);
  rig.service.unwatch(recorder);
}

TEST_CASE("AdbDeviceService tries again at once when asked") {
  FakeLauncher launcher;
  Rig rig(launcher);
  Recorder recorder;
  rig.service.watch(recorder);
  rig.run();
  // The server runs: a lost connection starts nothing.
  rig.emit(ports::Opened{rig.channel()});
  rig.emit(ports::Closed{rig.channel(), std::nullopt, std::nullopt});
  REQUIRE(recorder.snapshots.size() == 1U);
  CHECK(recorder.snapshots[0].error.has_value());
  CHECK(rig.reactor.opened.size() == 1U);

  rig.service.retry();
  rig.run();

  CHECK(rig.reactor.opened.size() == 2U);
  rig.service.unwatch(recorder);
}

}  // namespace
}  // namespace iv::device
