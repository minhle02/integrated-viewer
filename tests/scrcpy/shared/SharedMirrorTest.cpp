// The mirror that a backend shares, with the test as its helper: first the
// steps of the feature, then the port of the app on a router.
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../io/FakeReactor.h"
#include "TunnelMessages.h"
#include "iv/base/Looper.h"
#include "iv/io/Envelope.h"
#include "iv/mvu/Overloaded.h"
#include "iv/scrcpy/shared/SharedMirror.h"
#include "iv/scrcpy/shared/SharedMirrorUpdate.h"

namespace iv::scrcpy {
namespace {

using Messages = TunnelMessages;

class FakeDecoder final : public ports::VideoSink {
 public:
  std::expected<void, base::Error> push(ports::VideoPacket i_packet) override {
    packets.push_back(std::move(i_packet));
    if (failure) {
      return std::unexpected(*failure);
    }
    return {};
  }
  void reset() override { ++resets; }

  std::vector<ports::VideoPacket> packets;
  std::optional<base::Error> failure;
  uint32_t resets = 0U;
};

// A key frame that has an SPS in front.
std::string keyFrame() {
  const std::vector<uint8_t> sps = {
      0,    0,    0,    1,    0x67, 0x64, 0x00, 0x28, 0xAC, 0xD9, 0x40,
      0x78, 0x02, 0x27, 0xE5, 0xC0, 0x44, 0x00, 0x00, 0x03, 0x00, 0x04,
      0x00, 0x00, 0x03, 0x00, 0xF0, 0x3C, 0x60, 0xC6, 0x58};
  return std::string(sps.begin(), sps.end()) + "KEY";
}

MirrorRequest requestOf(const uint64_t i_ticket) {
  MirrorRequest out;
  out.serial = "R1";
  out.ticket = i_ticket;
  return out;
}

// The feature, and what it asked for since the last take.
class Rig {
 public:
  explicit Rig(const bool i_hasDecoder = true)
      : m_state(SharedMirrorUpdate::initial(
            io::Reply<SharedMirrorMsg>(std::make_shared<Target>(answers)),
            i_hasDecoder ? &decoder : nullptr, {})) {}

  void apply(SharedMirrorMsg i_msg) {
    auto step = SharedMirrorUpdate::apply(std::move(m_state), std::move(i_msg));
    m_state = std::move(step.state);
    for (auto& out : step.out) {
      std::visit(mvu::Overloaded{
                     [this](MirrorEvent& i_event) {
                       events.push_back(std::move(i_event));
                     },
                     [this](io::Effect& i_effect) { take(i_effect); },
                 },
                 out);
    }
  }
  // The task of the decoder runs, and answers.
  void decode() {
    while (!tasks.empty()) {
      const auto task = std::move(tasks.front());
      tasks.erase(tasks.begin());
      task->run();
      while (!answers.empty()) {
        SharedMirrorMsg answer = std::move(answers.front());
        answers.erase(answers.begin());
        apply(std::move(answer));
      }
    }
  }
  void opened() { apply(ports::IoEvent{ports::Opened{key()}}); }
  void helper(std::vector<std::byte> i_message) {
    apply(ports::IoEvent{ports::Received{key(), std::move(i_message)}});
  }
  void closed(const std::string& i_why) {
    apply(ports::IoEvent{ports::Closed{
        key(), base::Error{base::ERROR_CODE_IO, i_why}, std::nullopt}});
  }
  // A mirror that runs, with no events left.
  void run() {
    apply(SharedStart{requestOf(7U)});
    opened();
    helper(Messages::started(800U, 1336U));
    events.clear();
    sent.clear();
  }
  // The last event.
  template <class Event>
  const Event& last() const {
    REQUIRE_FALSE(events.empty());
    const auto* const event = std::get_if<Event>(&events.back());
    REQUIRE(event != nullptr);
    return *event;
  }

  FakeDecoder decoder;
  std::vector<SharedMirrorMsg> answers;
  std::vector<std::unique_ptr<ports::Task>> tasks;
  std::vector<MirrorEvent> events;
  std::vector<std::vector<std::byte>> sent;
  std::vector<uint32_t> openedOn;
  std::vector<uint32_t> closedOn;
  std::vector<uint32_t> timers;  // in the order of their starts

 private:
  class Target final : public io::ReplyTarget<SharedMirrorMsg> {
   public:
    explicit Target(std::vector<SharedMirrorMsg>& o_answers)
        : m_answers(o_answers) {}
    void post(SharedMirrorMsg i_msg) override {
      m_answers.push_back(std::move(i_msg));
    }

   private:
    std::vector<SharedMirrorMsg>& m_answers;
  };

  ports::ChannelKey key() const {
    REQUIRE_FALSE(openedOn.empty());
    return {1U, openedOn.back()};
  }
  void take(io::Effect& i_effect) {
    if (auto* const submit = std::get_if<io::Submit>(&i_effect)) {
      tasks.push_back(std::move(submit->task));
    } else if (auto* const send = std::get_if<io::Send>(&i_effect)) {
      sent.push_back(std::move(send->bytes));
    } else if (const auto* const open = std::get_if<io::Open>(&i_effect)) {
      CHECK(std::holds_alternative<ports::MirrorHelper>(open->to));
      openedOn.push_back(open->channel);
    } else if (const auto* const close = std::get_if<io::Close>(&i_effect)) {
      closedOn.push_back(close->channel);
    } else if (const auto* const start =
                   std::get_if<io::StartTimer>(&i_effect)) {
      timers.push_back(start->timer);
    }
  }

  SharedMirrorState m_state;
};

TEST_CASE("SharedMirror: a start joins, then the size, the video and the end") {
  Rig rig;
  rig.apply(SharedStart{requestOf(7U)});
  CHECK(rig.last<PhaseChanged>().step == MIRROR_STEP_JOINING);
  rig.apply(SharedControl{BackOrScreenOn{}});
  CHECK(rig.sent.empty());  // dropped: no mirror runs yet
  rig.opened();
  REQUIRE(rig.sent.size() == 1U);
  CHECK(Messages::read(rig.sent[0]).body_as_OpenMirror() != nullptr);

  rig.helper(Messages::started(800U, 1336U));
  CHECK(rig.last<Started>().ticket == 7U);
  CHECK(rig.last<Started>().deviceName == "Pixel");
  CHECK(rig.last<Started>().height == 1336U);
  rig.helper(Messages::packet(keyFrame(), true, 10U));
  rig.helper(Messages::sized(1336U, 800U));
  CHECK(rig.last<VideoSized>().width == 1336U);
  rig.decode();
  rig.helper(Messages::packet("NEXT", false, 20U));
  rig.decode();
  REQUIRE(rig.decoder.packets.size() == 2U);
  CHECK(rig.decoder.packets[0].codec == "avc1.640028");
  CHECK(rig.decoder.packets[0].width == 800U);
  CHECK(rig.decoder.packets[1].width == 1336U);
  CHECK(rig.decoder.packets[1].pts == 20U);

  rig.apply(SharedControl{BackOrScreenOn{}});
  CHECK(Messages::read(rig.sent.back()).body_as_MirrorInput() != nullptr);
  rig.apply(SharedStop{});
  rig.decode();
  CHECK_FALSE(rig.last<Stopped>().error.has_value());
  CHECK(rig.closedOn == std::vector<uint32_t>{rig.openedOn.back()});
  CHECK(rig.decoder.resets == 1U);
}

TEST_CASE("SharedMirror: the reason of each end") {
  Rig rig;
  rig.run();
  std::string why;
  SECTION("the helper says why") {
    rig.helper(Messages::failed("the device went away"));
    why = "the device went away";
  }
  SECTION("the helper ends") {
    rig.closed("the helper ended");
    why = "the helper ended";
  }
  SECTION("the decoder fails") {
    rig.decoder.failure = base::Error{base::ERROR_CODE_IO, "bad video"};
    rig.helper(Messages::packet(keyFrame(), true, 1U));
    rig.decode();
    why = "bad video";
  }
  SECTION("a first key frame with no SPS") {
    rig.helper(Messages::packet("KEY", true, 1U));
    why = "the first key frame of the shared mirror has no SPS";
  }
  SECTION("no size") {
    rig.helper(Messages::sized(0U, 800U));
    why = "the shared mirror gave no video size";
  }
  const Stopped& stopped = rig.last<Stopped>();
  CHECK(stopped.ticket == 7U);
  REQUIRE(stopped.error.has_value());
  CHECK(stopped.error.value_or(base::Error{}).message == why);
}

TEST_CASE("SharedMirror: a start waits for a helper, up to the limit") {
  Rig rig;
  rig.apply(SharedStart{requestOf(7U)});
  REQUIRE(rig.timers.size() == 1U);
  const uint32_t limit = rig.timers[0];
  rig.closed("the mirror source is not connected");
  CHECK(rig.events.size() == 1U);  // only the phase
  REQUIRE(rig.timers.size() == 2U);
  rig.apply(io::TimerFired{rig.timers[1]});
  CHECK(rig.openedOn.size() == 2U);

  SECTION("it comes") {
    rig.opened();
    rig.helper(Messages::started(800U, 1336U));
    CHECK(rig.last<Started>().ticket == 7U);
    rig.apply(io::TimerFired{limit});  // on its way already
    CHECK(rig.last<Started>().ticket == 7U);
  }
  SECTION("it does not") {
    rig.closed("the mirror source is not connected");
    rig.apply(io::TimerFired{limit});
    CHECK(rig.last<Stopped>().error.value_or(base::Error{}).message ==
          "the mirror source is not connected");
  }
  SECTION("it comes, and does not know the messages of a mirror") {
    rig.opened();
    rig.apply(io::TimerFired{limit});
    CHECK(rig.last<Stopped>().error.value_or(base::Error{}).message ==
          "the shared mirror did not start in time");
  }
}

TEST_CASE("SharedMirror: with no decoder, a start ends with an error") {
  Rig rig(false);
  rig.apply(SharedStart{requestOf(7U)});
  CHECK(rig.last<Stopped>().error.has_value());
  CHECK(rig.openedOn.empty());
}

TEST_CASE("SharedMirror: a decoder that is behind asks for a new video") {
  Rig rig;
  rig.run();
  rig.helper(Messages::packet(keyFrame(), true, 1U));  // a task has it
  for (uint64_t each = 0U; each <= DecodeQueue::MOST_WAITING; ++each) {
    rig.helper(Messages::packet("P", false, 2U + each));
  }
  REQUIRE(rig.sent.size() == 1U);
  CHECK(Messages::read(rig.sent[0]).body_as_RequestKeyFrame() != nullptr);
  rig.helper(Messages::packet("LATE", false, 90U));
  rig.helper(Messages::packet(keyFrame(), true, 91U));
  rig.decode();
  REQUIRE(rig.decoder.packets.size() == 2U);
  CHECK(rig.decoder.packets[1].pts == 91U);
}

TEST_CASE("SharedMirror: the displays, with the built-in screen first") {
  Rig rig;
  rig.apply(SharedListDisplays{"R1", 3U});
  rig.opened();
  REQUIRE(rig.sent.size() == 1U);
  CHECK(Messages::read(rig.sent[0]).body_as_ListDisplays() != nullptr);
  SECTION("they come") {
    rig.helper(Messages::displays());
    const DisplaysListed& listed = rig.last<DisplaysListed>();
    CHECK(listed.ticket == 3U);
    REQUIRE(listed.displays.size() == 2U);
    CHECK(listed.displays[0].id == 0U);
    CHECK(listed.displays[0].isBuiltIn());
    CHECK_FALSE(listed.displays[1].device.has_value());
  }
  SECTION("the helper has none") {
    rig.helper(Messages::failed("no such device"));
    CHECK(rig.last<DisplaysListed>().error.value_or(base::Error{}).message ==
          "no such device");
  }
  SECTION("no answer") {
    rig.apply(io::TimerFired{rig.timers.at(0U)});
    CHECK(rig.last<DisplaysListed>().error.has_value());
  }
  SECTION("a newer list takes its place") {
    rig.apply(SharedListDisplays{"R1", 4U});
    CHECK(rig.events.empty());
    CHECK(rig.closedOn.size() == 1U);
    rig.opened();
    rig.helper(Messages::displays());
    CHECK(rig.last<DisplaysListed>().ticket == 4U);
  }
}

class InlineExecutor final : public ports::Executor {
 public:
  void post(std::unique_ptr<ports::Task> i_task) override { i_task->run(); }
};

TEST_CASE("SharedMirror: the calls of the app reach the helper's channel") {
  base::Looper<io::Envelope> looper;
  io::FakeReactor reactor;
  InlineExecutor inlined;
  io::Router router(looper, reactor, io::Executors{inlined, inlined});
  FakeDecoder decoder;
  uint32_t wakes = 0U;
  SharedMirror mirror(router, &decoder, [&wakes] { ++wakes; });
  const auto run = [&] {
    while (looper.loopOnce(router)) {
    }
  };
  mirror.start(requestOf(1U));
  run();
  REQUIRE(reactor.opened.size() == 1U);
  CHECK(std::holds_alternative<ports::MirrorHelper>(reactor.endpoints[0]));
  CHECK(mirror.drain().size() == 1U);
  reactor.emit(ports::Opened{reactor.opened[0]});
  reactor.emit(
      ports::Received{reactor.opened[0], Messages::started(800U, 1336U)});
  run();
  const auto events = mirror.drain();
  REQUIRE(events.size() == 1U);
  CHECK(std::holds_alternative<Started>(events[0]));
  CHECK(wakes == 2U);
  mirror.send(BackOrScreenOn{});
  mirror.stop();
  run();
  CHECK(reactor.sent.size() == 2U);
  CHECK(reactor.closed.size() == 1U);
}

}  // namespace
}  // namespace iv::scrcpy
