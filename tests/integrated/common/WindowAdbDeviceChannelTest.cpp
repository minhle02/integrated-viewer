// The adbDeviceChannel of a window, on the device jobs, on a router that the
// test runs by hand with a fake reactor. AdbDeviceJobsClientTest checks the
// jobs themselves.

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../io/FakeReactor.h"
#include "WindowAdbDeviceChannel.h"
#include "iv/adbdevicejobs/AdbDeviceJobsHub.h"
#include "iv/base/ByteSource.h"
#include "iv/base/Looper.h"
#include "iv/io/Envelope.h"
#include "iv/io/Router.h"
#include "iv/ports/Executor.h"

namespace iv::apps {
namespace {

// Runs each task where it is posted: the loop is the test's own thread.
class InlineExecutor final : public ports::Executor {
 public:
  void post(std::unique_ptr<ports::Task> i_task) override { i_task->run(); }
};

std::string request(const std::string_view i_text) {
  return std::format("{:04x}{}", i_text.size(), i_text);
}

// A channel whose device the test chooses.
class Rig {
 public:
  Rig()
      : router(looper, reactor, io::Executors{inlined, inlined}),
        hub(router),
        channel(hub, [this] { return serial; }, [] {}) {}

  // Handles all that waits.
  void run() {
    while (looper.loopOnce(router)) {
    }
  }

  ports::ChannelKey key(const size_t i_index) const {
    REQUIRE(reactor.opened.size() > i_index);
    return reactor.opened[i_index];
  }

  void emit(ports::IoEvent i_event) {
    reactor.emit(std::move(i_event));
    run();
  }

  void received(const size_t i_index, const std::string& i_text) {
    emit(ports::Received{key(i_index), io::FakeReactor::bytes(i_text)});
  }

  // The adb server accepts the stream of the i-th channel.
  void accept(const size_t i_index) {
    emit(ports::Opened{key(i_index)});
    received(i_index, "OKAY");
    received(i_index, "OKAY");
  }

  std::string sentOn(const size_t i_index) const {
    const ports::ChannelKey wanted = key(i_index);
    std::string text;
    for (const auto& [on, bytes] : reactor.sent) {
      if (on.local == wanted.local && on.owner == wanted.owner) {
        text += io::FakeReactor::text(bytes);
      }
    }
    return text;
  }

  base::Looper<io::Envelope> looper;
  io::FakeReactor reactor;
  InlineExecutor inlined;
  io::Router router;
  adbdevicejobs::AdbDeviceJobsHub hub;
  std::optional<std::string> serial;
  WindowAdbDeviceChannel channel;
};

}  // namespace

TEST_CASE("WindowAdbDeviceChannel: with no device, each call gets no device") {
  Rig rig;
  CHECK_FALSE(rig.channel.ready());
  rig.channel.shell("ls");
  const uint64_t ticket =
      rig.channel.exec("getprop a", std::chrono::milliseconds(500));
  const auto stream = rig.channel.spawn("logcat");
  const auto job = rig.channel.push(base::MemorySource::ofText("abc"),
                                    "/data/local/tmp/x", 0644U);
  rig.run();

  CHECK(rig.reactor.opened.empty());
  const auto answers = rig.channel.takeExecDone();
  REQUIRE(answers.size() == 1U);
  CHECK(answers[0].ticket == ticket);
  CHECK(answers[0].status == plugin::EXEC_STATUS_NO_DEVICE);
  CHECK(rig.channel.takeExecDone().empty());
  REQUIRE(stream != nullptr);
  CHECK(stream->phase() == plugin::STREAM_PHASE_ENDED);
  CHECK(stream->error() == plugin::STREAM_ERROR_NO_DEVICE);
  REQUIRE(job != nullptr);
  CHECK(job->status() == plugin::JOB_STATUS_NO_DEVICE);
}

TEST_CASE("WindowAdbDeviceChannel: exec runs on the chosen device") {
  Rig rig;
  rig.serial = "R1";
  CHECK(rig.channel.ready());
  const uint64_t ticket =
      rig.channel.exec("getprop a", std::chrono::milliseconds(500));
  rig.run();
  rig.accept(0U);
  CHECK(rig.sentOn(0U) ==
        request("host:transport:R1") + request("shell:getprop a"));
  rig.received(0U, "hello\n");
  rig.emit(ports::Closed{rig.key(0U), std::nullopt, std::nullopt});

  const auto answers = rig.channel.takeExecDone();
  REQUIRE(answers.size() == 1U);
  CHECK(answers[0].ticket == ticket);
  CHECK(answers[0].status == plugin::EXEC_STATUS_OK);
  CHECK(answers[0].output == "hello\n");
}

TEST_CASE("WindowAdbDeviceChannel: openTunnel reads the address") {
  Rig rig;
  rig.serial = "R1";
  const auto tcp = rig.channel.openTunnel("tcp:8080");
  const auto local = rig.channel.openTunnel("localabstract:scrcpy");
  rig.run();
  rig.accept(0U);
  rig.accept(1U);
  CHECK(rig.sentOn(0U) == request("host:transport:R1") + request("tcp:8080"));
  CHECK(rig.sentOn(1U) ==
        request("host:transport:R1") + request("localabstract:scrcpy"));
  CHECK(tcp->phase() == plugin::STREAM_PHASE_OPEN);
}

TEST_CASE("WindowAdbDeviceChannel: another device ends the streams") {
  Rig rig;
  rig.serial = "R1";
  const auto stream = rig.channel.openTunnel("tcp:80");
  rig.run();
  rig.accept(0U);
  REQUIRE(stream->phase() == plugin::STREAM_PHASE_OPEN);

  // The frame after the change.
  rig.serial = "R2";
  CHECK(rig.channel.takeExecDone().empty());
  CHECK(stream->phase() == plugin::STREAM_PHASE_ENDED);
  CHECK(stream->error() == plugin::STREAM_ERROR_NO_DEVICE);
}

TEST_CASE("WindowAdbDeviceChannel: at most MOST_STREAMS are open") {
  Rig rig;
  rig.serial = "R1";
  std::vector<std::shared_ptr<plugin::DeviceStream>> streams;
  for (size_t index = 0U; index < plugin::AdbDeviceChannel::MOST_STREAMS;
       ++index) {
    streams.push_back(rig.channel.spawn("cat"));
    REQUIRE(streams.back() != nullptr);
  }
  CHECK(rig.channel.spawn("cat") == nullptr);
  // A stream that ends makes room.
  streams.front()->close();
  CHECK(rig.channel.spawn("cat") != nullptr);
}

}  // namespace iv::apps
