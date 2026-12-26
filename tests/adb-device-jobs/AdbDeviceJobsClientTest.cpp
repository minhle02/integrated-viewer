// The clients on the hub, on a router that the test runs by hand with a fake
// reactor: the calls reach the hub, and its news reaches the answers, the
// streams and the copies. AdbDeviceJobsUpdateTest checks the steps.

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../io/FakeReactor.h"
#include "iv/adb/ShellPacket.h"
#include "iv/adbdevicejobs/AdbDeviceJobsClient.h"
#include "iv/adbdevicejobs/AdbDeviceJobsHub.h"
#include "iv/adbdevicejobs/JobPush.h"
#include "iv/adbdevicejobs/JobStream.h"
#include "iv/base/ByteSource.h"
#include "iv/base/Error.h"
#include "iv/base/Looper.h"
#include "iv/io/Envelope.h"
#include "iv/io/Router.h"
#include "iv/ports/Executor.h"

namespace iv::adbdevicejobs {
namespace {

// Runs each task where it is posted: the loop is the test's own thread.
class InlineExecutor final : public ports::Executor {
 public:
  void post(std::unique_ptr<ports::Task> i_task) override { i_task->run(); }
};

std::string request(const std::string_view i_text) {
  return std::format("{:04x}{}", i_text.size(), i_text);
}

std::string refusal(const std::string_view i_reason) {
  return std::format("FAIL{:04x}{}", i_reason.size(), i_reason);
}

std::string syncOkay() { return std::string("OKAY\0\0\0\0", 8U); }

std::string shellPacket(const adb::ShellPacketId i_id,
                        const std::string_view i_text) {
  return io::FakeReactor::text(adb::ShellPacket::encode(
      i_id, io::FakeReactor::bytes(std::string(i_text))));
}

class Rig {
 public:
  Rig()
      : router(looper, reactor, io::Executors{inlined, inlined}),
        hub(router),
        client(
            std::make_unique<AdbDeviceJobsClient>(hub, [this] { ++wakes; })) {}

  // Handles all that waits.
  void run() {
    while (looper.loopOnce(router)) {
    }
  }

  // The i-th channel that the hub opened.
  ports::ChannelKey key(const size_t i_index) const {
    REQUIRE(reactor.opened.size() > i_index);
    return reactor.opened[i_index];
  }

  void emit(ports::IoEvent i_event) {
    reactor.emit(std::move(i_event));
    run();
  }

  void opened(const size_t i_index) { emit(ports::Opened{key(i_index)}); }

  void received(const size_t i_index, const std::string& i_text) {
    emit(ports::Received{key(i_index), io::FakeReactor::bytes(i_text)});
  }

  void closed(const size_t i_index,
              std::optional<base::Error> i_error = std::nullopt) {
    emit(ports::Closed{key(i_index), std::move(i_error), std::nullopt});
  }

  // The adb server accepts the stream of the i-th channel.
  void accept(const size_t i_index) {
    opened(i_index);
    received(i_index, "OKAY");
    received(i_index, "OKAY");
  }

  // What was written on the i-th channel.
  std::string sentOn(const size_t i_index) const {
    const ports::ChannelKey channel = key(i_index);
    std::string text;
    for (const auto& [on, bytes] : reactor.sent) {
      if (on.local == channel.local && on.owner == channel.owner) {
        text += io::FakeReactor::text(bytes);
      }
    }
    return text;
  }

  static bool same(const ports::ChannelKey i_one,
                   const ports::ChannelKey i_other) {
    return i_one.owner == i_other.owner && i_one.local == i_other.local;
  }

  size_t closedCount(const size_t i_index) const {
    size_t found = 0U;
    for (const ports::ChannelKey& channel : reactor.closed) {
      if (same(channel, key(i_index))) {
        ++found;
      }
    }
    return found;
  }

  // A stream to a TCP port that is open, with the number of its channel.
  std::shared_ptr<JobStream> openTcp(const size_t i_index) {
    auto stream = std::make_shared<JobStream>();
    client->openStream("R1", stream, StreamTarget{STREAM_KIND_TCP, "", 80U});
    run();
    accept(i_index);
    return stream;
  }

  base::Looper<io::Envelope> looper;
  io::FakeReactor reactor;
  InlineExecutor inlined;
  io::Router router;
  AdbDeviceJobsHub hub;
  uint32_t wakes = 0U;
  std::unique_ptr<AdbDeviceJobsClient> client;
};

}  // namespace

TEST_CASE("AdbDeviceJobsClient: exec tells its answer with its ticket") {
  Rig rig;
  rig.client->exec("R1", "getprop a", 5U, std::chrono::milliseconds(500));
  rig.run();
  rig.accept(0U);
  CHECK(rig.sentOn(0U) ==
        request("host:transport:R1") + request("shell:getprop a"));
  rig.received(0U, "hel");
  rig.received(0U, "lo\n");
  rig.closed(0U);

  const auto answers = rig.client->takeShellDone();
  REQUIRE(answers.size() == 1U);
  const ShellDone* const done = &answers[0];
  CHECK(done->ticket == 5U);
  CHECK(done->status == SHELL_STATUS_OK);
  CHECK(done->output == "hello\n");
}

TEST_CASE("AdbDeviceJobsClient: the bytes of a stream reach the JobStream") {
  Rig rig;
  const auto stream = rig.openTcp(0U);
  CHECK(stream->state() == STREAM_STATE_OPEN);
  CHECK_FALSE(stream->separate());
  CHECK(rig.sentOn(0U) == request("host:transport:R1") + request("tcp:80"));

  const uint32_t before = rig.wakes;
  rig.received(0U, "hello");
  CHECK(rig.wakes > before);  // the stream's wake is the client's
  CHECK(stream->take(STREAM_OUTPUT_STDOUT, 100U) == "hello");

  rig.closed(0U);
  CHECK(stream->state() == STREAM_STATE_ENDED);
  CHECK(stream->fault() == STREAM_FAULT_NONE);
}

TEST_CASE(
    "AdbDeviceJobsClient: a process with shell protocol 2 keeps its parts "
    "apart") {
  Rig rig;
  const auto stream = std::make_shared<JobStream>();
  rig.client->openStream("R1", stream,
                         StreamTarget{STREAM_KIND_PROCESS, "logcat", 0U});
  rig.run();
  // The features first, on a channel of their own.
  rig.opened(0U);
  CHECK(rig.sentOn(0U) == request("host-serial:R1:features"));
  rig.received(0U, "OKAY");
  rig.received(0U, request("shell_v2,cmd"));
  rig.accept(1U);
  CHECK(rig.sentOn(1U) ==
        request("host:transport:R1") + request("shell,v2,raw:logcat"));
  CHECK(stream->state() == STREAM_STATE_OPEN);
  CHECK(stream->separate());

  rig.received(1U, shellPacket(adb::SHELL_PACKET_ID_STDOUT, "out") +
                       shellPacket(adb::SHELL_PACKET_ID_STDERR, "err") +
                       shellPacket(adb::SHELL_PACKET_ID_EXIT, "\x07"));
  CHECK(stream->take(STREAM_OUTPUT_STDOUT, 100U) == "out");
  CHECK(stream->take(STREAM_OUTPUT_STDERR, 100U) == "err");
  CHECK(stream->exitCode() == 7);
  CHECK(stream->state() == STREAM_STATE_ENDED);
  CHECK(stream->fault() == STREAM_FAULT_NONE);
}

TEST_CASE("AdbDeviceJobsClient: a stream that fails to open ends as failed") {
  Rig rig;
  const auto stream = std::make_shared<JobStream>();
  rig.client->openStream("R1", stream, StreamTarget{STREAM_KIND_TCP, "", 9U});
  rig.run();
  rig.opened(0U);
  rig.received(0U, "OKAY");
  rig.received(0U, refusal("connection refused"));
  CHECK(stream->state() == STREAM_STATE_ENDED);
  CHECK(stream->fault() == STREAM_FAULT_FAILED);
  CHECK(stream->message() == "connection refused");
}

TEST_CASE(
    "AdbDeviceJobsClient: what the app sends goes out, the next after it is "
    "written") {
  Rig rig;
  const auto stream = rig.openTcp(0U);
  rig.reactor.sent.clear();

  stream->send("one");
  rig.run();
  REQUIRE(rig.reactor.sent.size() == 1U);
  CHECK(io::FakeReactor::text(rig.reactor.sent[0].second) == "one");

  // The next bytes wait for the device to take the first.
  stream->send("two");
  stream->send("three");
  rig.run();
  CHECK(rig.reactor.sent.size() == 1U);

  rig.emit(ports::Sent{rig.key(0U)});
  REQUIRE(rig.reactor.sent.size() == 2U);
  CHECK(io::FakeReactor::text(rig.reactor.sent[1].second) == "twothree");

  rig.emit(ports::Sent{rig.key(0U)});
  CHECK(rig.reactor.sent.size() == 2U);
  // Nothing waits: the next send goes at once.
  stream->send("four");
  rig.run();
  REQUIRE(rig.reactor.sent.size() == 3U);
  CHECK(io::FakeReactor::text(rig.reactor.sent[2].second) == "four");
}

TEST_CASE("AdbDeviceJobsClient: the end of the app's input is sent") {
  Rig rig;
  const auto stream = std::make_shared<JobStream>();
  rig.client->openStream("R1", stream,
                         StreamTarget{STREAM_KIND_PROCESS, "cat", 0U});
  rig.run();
  rig.opened(0U);
  rig.received(0U, "OKAY");
  rig.received(0U, request("shell_v2"));
  rig.accept(1U);
  rig.reactor.sent.clear();

  stream->closeInput();
  rig.run();
  REQUIRE(rig.reactor.sent.size() == 1U);
  CHECK(io::FakeReactor::text(rig.reactor.sent[0].second) ==
        shellPacket(adb::SHELL_PACKET_ID_CLOSE_STDIN, ""));
}

TEST_CASE(
    "AdbDeviceJobsClient: a full stream pauses the channel, taking resumes "
    "it") {
  Rig rig;
  const auto stream = rig.openTcp(0U);
  rig.received(0U, std::string(JobStream::MOST_WAITING + 10U, 'x'));
  REQUIRE(rig.reactor.paused.size() == 1U);
  CHECK(rig.reactor.paused[0].local == rig.key(0U).local);
  CHECK(rig.reactor.resumed.empty());

  // Taking bytes leaves room: the channel reads again.
  CHECK(stream->take(STREAM_OUTPUT_STDOUT, JobStream::MOST_WAITING).size() ==
        JobStream::MOST_WAITING);
  rig.run();
  REQUIRE(rig.reactor.resumed.size() == 1U);
  CHECK(rig.reactor.resumed[0].local == rig.key(0U).local);
}

TEST_CASE("AdbDeviceJobsClient: closing the stream ends its connection") {
  Rig rig;
  const auto stream = rig.openTcp(0U);
  stream->close();
  rig.run();
  CHECK(stream->state() == STREAM_STATE_ENDED);
  CHECK(rig.closedCount(0U) == 1U);
}

TEST_CASE("AdbDeviceJobsClient: a push ends the JobPush with OK and wakes") {
  Rig rig;
  const auto push = std::make_shared<JobPush>();
  rig.client->push("R1", push, base::MemorySource::ofText("abc"), "/data/x",
                   0644U);
  rig.run();
  CHECK(push->status() == PUSH_STATUS_RUNNING);
  rig.accept(0U);
  // SEND, DATA and DONE are one write.
  const std::string sent = rig.sentOn(0U);
  CHECK(sent.find("SEND") != std::string::npos);
  CHECK(sent.find("/data/x,420") != std::string::npos);
  CHECK(sent.find("abc") != std::string::npos);
  CHECK(sent.find("DONE") != std::string::npos);
  rig.emit(ports::Sent{rig.key(0U)});
  CHECK(push->status() == PUSH_STATUS_RUNNING);

  const uint32_t before = rig.wakes;
  rig.received(0U, syncOkay());
  CHECK(push->status() == PUSH_STATUS_OK);
  CHECK(rig.wakes > before);
}

TEST_CASE(
    "AdbDeviceJobsClient: a push that the device refuses fails with the "
    "reason") {
  Rig rig;
  const auto push = std::make_shared<JobPush>();
  rig.client->push("R1", push, base::MemorySource::ofText("abc"), "/data/x",
                   0644U);
  rig.run();
  rig.accept(0U);
  rig.emit(ports::Sent{rig.key(0U)});
  std::string answer = "FAIL";
  answer.push_back('\x07');
  answer.append(3U, '\0');
  answer += "no room";
  rig.received(0U, answer);
  CHECK(push->status() == PUSH_STATUS_FAILED);
  CHECK(push->message() == "the device refused the file: no room");
}

TEST_CASE("AdbDeviceJobsClient: endAll ends streams and pushes at once") {
  Rig rig;
  const auto stream = rig.openTcp(0U);
  const auto push = std::make_shared<JobPush>();
  rig.client->push("R1", push, base::MemorySource::ofText("abc"), "/data/x",
                   0644U);
  rig.run();
  CHECK(push->status() == PUSH_STATUS_RUNNING);

  // Before the loop does anything: the app's side is ended already.
  rig.client->endAll();
  CHECK(stream->state() == STREAM_STATE_ENDED);
  CHECK(stream->fault() == STREAM_FAULT_NO_DEVICE);
  CHECK(push->status() == PUSH_STATUS_NO_DEVICE);

  // Then the loop lets go of their channels.
  rig.run();
  REQUIRE(rig.reactor.opened.size() == 2U);
  CHECK(rig.closedCount(0U) >= 1U);
  CHECK(rig.closedCount(1U) >= 1U);
}

TEST_CASE("AdbDeviceJobsClient: the destructor ends the streams and pushes") {
  Rig rig;
  const auto stream = rig.openTcp(0U);
  const auto push = std::make_shared<JobPush>();
  rig.client->push("R1", push, base::MemorySource::ofText("abc"), "/data/x",
                   0644U);
  rig.run();

  rig.client.reset();
  CHECK(stream->state() == STREAM_STATE_ENDED);
  CHECK(stream->fault() == STREAM_FAULT_NO_DEVICE);
  CHECK(push->status() == PUSH_STATUS_NO_DEVICE);
  // The hub lets go of the channels of the client that left.
  rig.run();
  CHECK(rig.closedCount(0U) >= 1U);
  CHECK(rig.closedCount(1U) >= 1U);
  // The client is gone: late news has nobody to go to.
  rig.received(0U, "late");
}

TEST_CASE("AdbDeviceJobsClient: two clients get only their own answers") {
  Rig rig;
  uint32_t wakesOther = 0U;
  AdbDeviceJobsClient second(rig.hub, [&wakesOther] { ++wakesOther; });
  rig.client->exec("R1", "first", 1U, std::chrono::milliseconds(500));
  second.exec("R2", "second", 2U, std::chrono::milliseconds(500));
  rig.run();
  // The queues are apart: both commands run.
  REQUIRE(rig.reactor.opened.size() == 2U);
  rig.accept(1U);
  rig.received(1U, "two");
  rig.closed(1U);
  CHECK(rig.client->takeShellDone().empty());
  const auto done = second.takeShellDone();
  REQUIRE(done.size() == 1U);
  CHECK(done[0].ticket == 2U);
  CHECK(done[0].output == "two");
  CHECK(wakesOther > 0U);
}

TEST_CASE("AdbDeviceJobsClient: a client that left gets no more news") {
  Rig rig;
  auto leaving = std::make_unique<AdbDeviceJobsClient>(rig.hub, [] {});
  leaving->exec("R1", "ls", 3U, std::chrono::milliseconds(500));
  rig.run();
  leaving.reset();
  rig.run();
  // The command's channel is closed, and its answer goes nowhere.
  REQUIRE(rig.reactor.opened.size() == 1U);
  CHECK(rig.closedCount(0U) >= 1U);
  rig.accept(0U);
  CHECK(rig.client->takeShellDone().empty());
}

}  // namespace iv::adbdevicejobs
