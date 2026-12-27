// The services on the hub, on a router that the test runs by hand with a fake
// reactor: the calls reach the hub, and its news reaches the events.
// MirrorHubUpdateTest checks the steps of the hub.

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "../../io/FakeReactor.h"
#include "iv/base/Error.h"
#include "iv/base/Looper.h"
#include "iv/io/Envelope.h"
#include "iv/io/Router.h"
#include "iv/ports/Executor.h"
#include "iv/ports/VideoSink.h"
#include "iv/scrcpy/mirror/MirrorHub.h"
#include "iv/scrcpy/mirror/MirrorService.h"

namespace iv::scrcpy {
namespace {

// Runs each task where it is posted: the loop is the test's own thread.
class InlineExecutor final : public ports::Executor {
 public:
  void post(std::unique_ptr<ports::Task> i_task) override { i_task->run(); }
};

class FakeDecoder final : public ports::VideoSink {
 public:
  std::expected<void, base::Error> push(
      ports::VideoPacket /*i_packet*/) override {
    return {};
  }
  void reset() override {}
};

std::string request(const std::string_view i_text) {
  return std::format("{:04x}{}", i_text.size(), i_text);
}

MirrorRequest requestOf(const uint64_t i_ticket) {
  MirrorRequest out;
  out.serial = "R1";
  out.ticket = i_ticket;
  return out;
}

// The first event of a kind, or null. It stays as long as the vector does.
template <class Event>
const Event* firstOf(const std::vector<MirrorEvent>& i_events) {
  for (const MirrorEvent& event : i_events) {
    if (const auto* const one = std::get_if<Event>(&event)) {
      return one;
    }
  }
  return nullptr;
}

template <class Event>
std::string messageOf(const Event* const i_event) {
  return i_event != nullptr && i_event->error ? i_event->error->message
                                              : std::string();
}

class Rig {
 public:
  Rig()
      : router(looper, reactor, io::Executors{inlined, inlined}),
        hub(router, std::vector<std::byte>(90U, std::byte{1})),
        service(std::make_unique<MirrorService>(hub, &decoder,
                                                [this] { ++wakes; })) {}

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

  base::Looper<io::Envelope> looper;
  io::FakeReactor reactor;
  InlineExecutor inlined;
  io::Router router;
  MirrorHub hub;
  FakeDecoder decoder;
  uint32_t wakes = 0U;
  std::unique_ptr<MirrorService> service;
};

}  // namespace

TEST_CASE("MirrorService: the events reach drain, and the wake is called") {
  Rig rig;
  rig.service->start(requestOf(1U));
  rig.run();

  // The start copies the server: the first request goes to the adb server.
  REQUIRE(rig.reactor.opened.size() == 1U);
  rig.opened(0U);
  CHECK(rig.sentOn(0U) == request("host:transport:R1"));
  CHECK(rig.wakes > 0U);
  const auto first = rig.service->drain();
  REQUIRE(first.size() == 1U);
  const auto* const phase = firstOf<PhaseChanged>(first);
  REQUIRE(phase != nullptr);
  CHECK(phase->ticket == 1U);
  CHECK(phase->step == MIRROR_STEP_PUSHING);
  CHECK(rig.service->drain().empty());

  const uint32_t before = rig.wakes;
  rig.closed(0U, base::Error{base::ERROR_CODE_IO, "no room on the device"});
  CHECK(rig.wakes > before);
  const auto events = rig.service->drain();
  const auto* const stopped = firstOf<Stopped>(events);
  REQUIRE(stopped != nullptr);
  CHECK(stopped->ticket == 1U);
  CHECK(messageOf(stopped) == "no room on the device");
}

TEST_CASE("MirrorService: a start without a decoder says it is missing") {
  Rig rig;
  const std::shared_ptr<MirrorService> bare =
      std::make_shared<MirrorService>(rig.hub, nullptr, [] {});
  bare->start(requestOf(9U));
  rig.run();
  const auto events = bare->drain();
  const auto* const stopped = firstOf<Stopped>(events);
  REQUIRE(stopped != nullptr);
  CHECK(stopped->ticket == 9U);
  CHECK(messageOf(stopped) == "the video decoder is missing");
  CHECK(rig.reactor.opened.empty());
}

TEST_CASE("MirrorService: a message with no mirror running is dropped") {
  Rig rig;
  rig.service->send(Touch{TOUCH_ACTION_UP, 1U, 1U, 10U, 10U});
  rig.run();
  CHECK(rig.service->drain().empty());
  CHECK(rig.reactor.sent.empty());
}

TEST_CASE("MirrorService: the displays are told with their ticket") {
  Rig rig;
  rig.service->listDisplays("R1", 7U);
  rig.run();
  rig.accept(0U);
  rig.received(0U, "nothing useful\n");
  rig.closed(0U);

  const auto events = rig.service->drain();
  const auto* const listed = firstOf<DisplaysListed>(events);
  REQUIRE(listed != nullptr);
  CHECK(listed->ticket == 7U);
  CHECK(messageOf(listed) == "the device lists no displays");
}

TEST_CASE("MirrorService: two services on one hub get only their own events") {
  Rig rig;
  uint32_t wakesOther = 0U;
  FakeDecoder other;
  MirrorService second(rig.hub, &other, [&wakesOther] { ++wakesOther; });
  rig.service->start(requestOf(1U));
  second.start(requestOf(2U));
  rig.run();

  // One mirror copies its server at a time: the first goes first.
  const auto one = rig.service->drain();
  REQUIRE(one.size() == 1U);
  const auto* const phase = firstOf<PhaseChanged>(one);
  REQUIRE(phase != nullptr);
  CHECK(phase->ticket == 1U);
  CHECK(second.drain().empty());
  CHECK(wakesOther == 0U);

  rig.opened(0U);
  rig.closed(0U, base::Error{base::ERROR_CODE_IO, "no room"});
  const auto first = rig.service->drain();
  REQUIRE(first.size() == 1U);
  const auto* const stopped = firstOf<Stopped>(first);
  REQUIRE(stopped != nullptr);
  CHECK(stopped->ticket == 1U);
  // The second one begins when the first has ended.
  const auto next = second.drain();
  REQUIRE(next.size() == 1U);
  const auto* const begun = firstOf<PhaseChanged>(next);
  REQUIRE(begun != nullptr);
  CHECK(begun->ticket == 2U);
  CHECK(wakesOther > 0U);
}

TEST_CASE("MirrorService: a service that left gets no more news") {
  Rig rig;
  auto leaving = std::make_unique<MirrorService>(rig.hub, &rig.decoder, [] {});
  leaving->listDisplays("R1", 3U);
  rig.run();
  leaving.reset();
  rig.run();
  // The listing's channel is closed, and its answer goes nowhere.
  REQUIRE(rig.reactor.opened.size() == 1U);
  CHECK(rig.closedCount(0U) >= 1U);
  rig.accept(0U);
  CHECK(rig.service->drain().empty());
}

}  // namespace iv::scrcpy
