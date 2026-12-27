// The hub of the helpers on a router that the test runs by hand with a fake
// reactor: a spawn opens a process channel, and the events of the channel reach
// the stream that the plugin reads.
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../io/FakeReactor.h"
#include "iv/base/Error.h"
#include "iv/base/Looper.h"
#include "iv/io/Envelope.h"
#include "iv/io/Router.h"
#include "iv/plugin/helper/HelperHub.h"
#include "iv/ports/Executor.h"

namespace iv::plugin {
namespace {

// Runs each task where it is posted: the loop is the test's own thread.
class InlineExecutor final : public ports::Executor {
 public:
  void post(std::unique_ptr<ports::Task> i_task) override { i_task->run(); }
};

ProcessRequest requestOf(std::string i_program) {
  ProcessRequest request;
  request.program = std::move(i_program);
  return request;
}

class Rig {
 public:
  Rig()
      : router(looper, reactor, io::Executors{inlined, inlined}),
        hub(router, [this] { ++wakes; }) {}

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
  void received(const size_t i_index, const std::string& i_text,
                const bool i_errors = false) {
    emit(ports::Received{key(i_index), io::FakeReactor::bytes(i_text),
                         i_errors});
  }
  std::string sentOn(const size_t i_index) const {
    std::string text;
    for (const auto& [on, bytes] : reactor.sent) {
      if (on.local == key(i_index).local) {
        text += io::FakeReactor::text(bytes);
      }
    }
    return text;
  }

  base::Looper<io::Envelope> looper;
  io::FakeReactor reactor;
  InlineExecutor inlined;
  io::Router router;
  uint32_t wakes = 0U;
  HelperHub hub;
};

}  // namespace

TEST_CASE(
    "HelperHub: a helper opens with its folder, its environment and its "
    "group") {
  Rig rig;
  ProcessRequest request = requestOf("/usr/bin/env");
  request.args = {"-i"};
  request.folder = "/tmp";
  request.environment = {{"NAME", "value"}};
  const auto stream = rig.hub.spawn(std::move(request));
  REQUIRE(stream);
  rig.run();
  REQUIRE(rig.reactor.endpoints.size() == 1U);
  const auto& process = std::get<ports::Process>(rig.reactor.endpoints[0]);
  CHECK(process.program == "/usr/bin/env");
  CHECK(process.words == std::vector<std::string>{"-i"});
  CHECK(process.folder == "/tmp");
  CHECK(process.environment.size() == 1U);
  CHECK(process.separateErrors);
  CHECK(process.ownGroup);
  CHECK(stream->phase() == STREAM_PHASE_OPENING);
  rig.emit(ports::Opened{rig.key(0U)});
  CHECK(stream->phase() == STREAM_PHASE_OPEN);
}

TEST_CASE(
    "HelperHub: the output and the errors come apart, then the exit code") {
  Rig rig;
  const auto stream = rig.hub.spawn(requestOf("/bin/sh"));
  rig.run();
  rig.emit(ports::Opened{rig.key(0U)});
  rig.received(0U, "out\n");
  rig.received(0U, "bad\n", true);
  CHECK(stream->take(STREAM_CHANNEL_STDOUT, 100U) == "out\n");
  CHECK(stream->takeLine(STREAM_CHANNEL_STDERR) == "bad");
  CHECK(rig.wakes > 0U);
  rig.emit(ports::Closed{rig.key(0U), std::nullopt, 3});
  CHECK(stream->phase() == STREAM_PHASE_ENDED);
  CHECK(stream->exitCode() == 3);
  CHECK(stream->error() == STREAM_ERROR_NONE);
}

TEST_CASE("HelperHub: the input goes in order, then its end") {
  Rig rig;
  const auto stream = rig.hub.spawn(requestOf("/bin/cat"));
  stream->write("before ");  // waits for the open
  rig.run();
  CHECK(rig.reactor.sent.empty());
  rig.emit(ports::Opened{rig.key(0U)});
  CHECK(rig.sentOn(0U) == "before ");
  stream->write("one ");
  stream->write("two");
  stream->closeInput();
  rig.run();
  CHECK(rig.sentOn(0U) == "before ");  // one write at a time
  CHECK(rig.reactor.inputClosed.empty());
  rig.emit(ports::Sent{rig.key(0U)});
  CHECK(rig.sentOn(0U) == "before one two");
  CHECK(rig.reactor.inputClosed.size() == 1U);
  rig.emit(ports::Sent{rig.key(0U)});
  CHECK(rig.reactor.inputClosed.size() == 1U);
}

TEST_CASE(
    "HelperHub: a program that does not start ends the stream with the "
    "reason") {
  Rig rig;
  const auto stream = rig.hub.spawn(requestOf("/no/such"));
  rig.run();
  base::Error error;
  error.message = "no such file";
  rig.emit(ports::Closed{rig.key(0U), error, std::nullopt});
  CHECK(stream->phase() == STREAM_PHASE_ENDED);
  CHECK(stream->error() == STREAM_ERROR_FAILED);
  CHECK(stream->message() == "no such file");
}

TEST_CASE("HelperHub: a close ends the process channel") {
  Rig rig;
  const auto stream = rig.hub.spawn(requestOf("/bin/cat"));
  rig.run();
  rig.emit(ports::Opened{rig.key(0U)});
  stream->close();
  rig.run();
  REQUIRE(rig.reactor.closed.size() == 1U);
  CHECK(rig.reactor.closed[0].local == rig.key(0U).local);
}

TEST_CASE(
    "HelperHub: a full queue stops the reads until the plugin takes some") {
  Rig rig;
  const auto stream = rig.hub.spawn(requestOf("/bin/cat"));
  rig.run();
  rig.emit(ports::Opened{rig.key(0U)});
  const std::string piece(size_t{1} << 20U, 'x');
  for (size_t each = 0U; each < 16U; ++each) {
    rig.received(0U, piece);
  }
  CHECK(rig.reactor.paused.size() == 1U);
  CHECK(stream->waiting(STREAM_CHANNEL_STDOUT) == ProcessHelpers::MOST_WAITING);
  static_cast<void>(
      stream->take(STREAM_CHANNEL_STDOUT, ProcessHelpers::MOST_WAITING));
  rig.run();
  CHECK(rig.reactor.resumed.size() == 1U);
}

TEST_CASE("HelperHub: no more than MOST_RUNNING helpers run") {
  Rig rig;
  std::vector<std::shared_ptr<DeviceStream>> streams;
  for (size_t each = 0U; each < ProcessHelpers::MOST_RUNNING; ++each) {
    streams.push_back(rig.hub.spawn(requestOf("/bin/cat")));
    REQUIRE(streams.back());
  }
  CHECK(rig.hub.spawn(requestOf("/bin/cat")) == nullptr);
  rig.run();
  // One that ends makes room.
  rig.emit(ports::Closed{rig.key(0U), std::nullopt, 0});
  CHECK(rig.hub.spawn(requestOf("/bin/cat")) != nullptr);
}

}  // namespace iv::plugin
