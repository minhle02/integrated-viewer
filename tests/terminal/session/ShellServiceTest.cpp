// The service on a router that the test runs by hand, with a fake reactor: the
// calls reach the shell, its output reaches the feed, and a full feed holds it
// back. ShellUpdateTest checks the steps of the shell.

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "../../io/FakeReactor.h"
#include "iv/adb/ShellPacket.h"
#include "iv/base/Looper.h"
#include "iv/io/Envelope.h"
#include "iv/io/Router.h"
#include "iv/ports/Executor.h"
#include "iv/terminal/core/Feed.h"
#include "iv/terminal/session/ShellService.h"

namespace iv::terminal {
namespace {

// The shell gives no tasks.
class NoExecutor final : public ports::Executor {
 public:
  void post(std::unique_ptr<ports::Task> /*i_task*/) override {}
};

std::string counted(const std::string_view i_text) {
  return std::format("{:04x}{}", i_text.size(), i_text);
}

std::string stdoutOf(const std::string& i_text) {
  return io::FakeReactor::text(adb::ShellPacket::encode(
      adb::SHELL_PACKET_ID_STDOUT, io::FakeReactor::bytes(i_text)));
}

class Rig {
 public:
  explicit Rig(const size_t i_feedLimit = size_t{1} << 20U)
      : feed(i_feedLimit),
        router(looper, reactor, io::Executors{none, none}),
        service(router, feed, [this] { ++wakes; }) {}

  // Handles all that waits.
  void run() {
    while (looper.loopOnce(router)) {
    }
  }

  // The key of the shell's channel i_local.
  ports::ChannelKey key(const uint32_t i_local) const {
    REQUIRE_FALSE(reactor.opened.empty());
    return {reactor.opened.front().owner, i_local};
  }

  void emit(ports::IoEvent i_event) {
    reactor.emit(std::move(i_event));
    run();
  }

  void received(const uint32_t i_local, const std::string& i_text) {
    emit(ports::Received{key(i_local), io::FakeReactor::bytes(i_text)});
  }

  // Starts a shell and opens it.
  void open() {
    service.start({"R1", 100U, 30U, 1U});
    run();
    emit(ports::Opened{key(ShellUpdate::CHANNEL_FEATURES)});
    received(ShellUpdate::CHANNEL_FEATURES, "OKAY" + counted("shell_v2"));
    emit(ports::Opened{key(ShellUpdate::CHANNEL_SHELL)});
    received(ShellUpdate::CHANNEL_SHELL, "OKAY");
    received(ShellUpdate::CHANNEL_SHELL, "OKAY");
  }

  std::string output() {
    std::string text;
    for (const Piece& piece : feed.take(size_t{1} << 20U)) {
      text += io::FakeReactor::text(piece.bytes);
    }
    return text;
  }

  Feed feed;
  base::Looper<io::Envelope> looper;
  io::FakeReactor reactor;
  NoExecutor none;
  io::Router router;
  uint32_t wakes = 0U;
  ShellService service;
};

TEST_CASE("ShellService: the shell's news and output reach the app") {
  Rig rig;
  rig.open();
  const auto events = rig.service.drain();
  REQUIRE(events.size() == 1U);
  CHECK(std::holds_alternative<Started>(events[0]));
  CHECK(rig.wakes > 0U);

  const uint32_t before = rig.wakes;
  rig.received(ShellUpdate::CHANNEL_SHELL, stdoutOf("$ "));
  CHECK(rig.wakes > before);
  CHECK(rig.output() == "$ ");

  rig.service.write("ls\r");
  rig.run();
  const auto& sent = rig.reactor.sent;
  REQUIRE_FALSE(sent.empty());
  CHECK(sent.back().first.local == ShellUpdate::CHANNEL_SHELL);
  CHECK(io::FakeReactor::text(sent.back().second) ==
        io::FakeReactor::text(adb::ShellPacket::encode(
            adb::SHELL_PACKET_ID_STDIN, io::FakeReactor::bytes("ls\r"))));

  rig.service.stop();
  rig.run();
  const auto ended = rig.service.drain();
  REQUIRE(ended.size() == 1U);
  CHECK(std::holds_alternative<Ended>(ended[0]));
}

TEST_CASE("ShellService: a full feed holds the shell back until it is read") {
  Rig rig(8U);
  rig.open();
  rig.received(ShellUpdate::CHANNEL_SHELL, stdoutOf("12345678"));
  rig.run();
  REQUIRE(rig.reactor.paused.size() == 1U);
  CHECK(rig.reactor.paused[0].local == ShellUpdate::CHANNEL_SHELL);
  CHECK(rig.reactor.resumed.empty());

  CHECK(rig.output() == "12345678");
  rig.run();
  REQUIRE(rig.reactor.resumed.size() == 1U);
  CHECK(rig.reactor.resumed[0].local == ShellUpdate::CHANNEL_SHELL);
}

}  // namespace
}  // namespace iv::terminal
