// The frames of a remote ADB source, and the reactor that speaks them, with a
// fake reactor inside: the test is the helper.
#include <flatbuffers/flatbuffers.h>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/platform/TunnelFrames.h"
#include "iv/platform/TunnelReactor.h"
#include "tunnel_generated.h"

namespace iv::platform {
namespace {

namespace fb = iv::tunnel::fb;

constexpr ports::ChannelKey HELPER{1U, 1U};
constexpr ports::ChannelKey ADB{2U, 2U};
constexpr ports::ChannelKey MIRROR{3U, 3U};
constexpr ports::ChannelKey OTHER_HELPER{1U, 4U};

std::vector<std::byte> bytesOf(const std::string& i_text) {
  const auto bytes = std::as_bytes(std::span(i_text));
  return {bytes.begin(), bytes.end()};
}

// What the helper sends: a frame of one of its kinds.
std::vector<std::byte> reply(const TunnelKind i_kind, const uint32_t i_channel,
                             const std::string& i_payload = {}) {
  return TunnelFrames::encode(i_kind, i_channel, bytesOf(i_payload));
}

struct Request {
  uint8_t kind = 0U;
  uint32_t channel = 0U;
  std::string payload;

  bool operator==(const Request&) const = default;
};

class FakeReactor final : public ports::Reactor {
 public:
  void wait(std::optional<base::Clock::time_point> /*i_deadline*/) override {}
  void wake() override {}
  void setSink(ports::IoSink& i_sink) override { sink = &i_sink; }
  void open(ports::ChannelKey i_channel,
            const ports::Endpoint& /*i_to*/) override {
    opened.push_back(i_channel.local);
  }
  void send(ports::ChannelKey i_channel,
            std::vector<std::byte> i_bytes) override {
    if (i_channel.local == OTHER_HELPER.local) {
      ++toOther;
      return;
    }
    if (i_channel.local != HELPER.local) {
      passed.emplace_back(reinterpret_cast<const char*>(i_bytes.data()),
                          i_bytes.size());
      return;
    }
    TunnelFrames app(TUNNEL_SENDER_APP);
    app.feed(i_bytes);
    const auto frame = app.next();
    REQUIRE(frame.has_value());
    REQUIRE(frame->has_value());
    const TunnelFrame sent = frame->value_or(TunnelFrame{});
    Request request;
    request.kind = sent.kind;
    request.channel = sent.channel;
    request.payload.assign(reinterpret_cast<const char*>(sent.payload.data()),
                           sent.payload.size());
    requests.push_back(std::move(request));
  }
  void closeInput(ports::ChannelKey i_channel) override {
    inputsClosed.push_back(i_channel.local);
  }
  void pauseRead(ports::ChannelKey /*i_channel*/) override {}
  void resumeRead(ports::ChannelKey /*i_channel*/) override {}
  void close(ports::ChannelKey i_channel) override {
    closed.push_back(i_channel.local);
  }

  ports::IoSink* sink = nullptr;
  std::vector<uint32_t> opened;
  std::vector<uint32_t> closed;
  std::vector<uint32_t> inputsClosed;
  std::vector<std::string> passed;
  std::vector<Request> requests;
  uint32_t toOther = 0U;  // messages to OTHER_HELPER
};

class Sink final : public ports::IoSink {
 public:
  void deliver(ports::IoEvent i_event) override {
    events.push_back(std::move(i_event));
  }
  std::vector<ports::IoEvent> events;
};

struct Rig {
  Rig() {
    auto made = std::make_unique<FakeReactor>();
    inner = made.get();
    reactor = std::make_unique<TunnelReactor>(std::move(made));
    reactor->setSink(sink);
  }
  // Remote, with the helper running.
  void serve() {
    reactor->useAdb(true);
    reactor->serveAdbFrom(HELPER);
    static_cast<void>(asked());  // the hello
  }
  void fromHelper(std::vector<std::byte> i_bytes) {
    inner->sink->deliver(ports::Received{HELPER, std::move(i_bytes)});
    reactor->wait(std::nullopt);
  }
  // The events since the last take.
  std::vector<ports::IoEvent> take() {
    reactor->wait(std::nullopt);
    return std::exchange(sink.events, {});
  }
  std::vector<Request> asked() { return std::exchange(inner->requests, {}); }
  // Opens ADB, and lets the helper say yes. The number of the channel.
  uint32_t openAdb() {
    static_cast<void>(asked());
    reactor->open(ADB, ports::AdbServer{});
    const std::vector<Request> requests = asked();
    REQUIRE(requests.size() == 1U);
    REQUIRE(requests[0].kind == TUNNEL_KIND_OPEN);
    const uint32_t number = requests[0].channel;
    fromHelper(reply(TUNNEL_KIND_OPENED, number));
    return number;
  }

  Sink sink;
  FakeReactor* inner = nullptr;
  std::unique_ptr<TunnelReactor> reactor;
};

template <class Event>
const Event& only(const std::vector<ports::IoEvent>& i_events) {
  REQUIRE(i_events.size() == 1U);
  const auto* const event = std::get_if<Event>(i_events.data());
  REQUIRE(event != nullptr);
  return *event;
}

}  // namespace

TEST_CASE("TunnelFrames: a frame that comes in pieces is one frame") {
  const std::vector<std::byte> bytes = reply(TUNNEL_KIND_DATA, 7U, "hello");
  TunnelFrames frames;
  for (size_t index = 0U; index + 1U < bytes.size(); ++index) {
    frames.feed(std::span(bytes).subspan(index, 1U));
    const auto none = frames.next();
    REQUIRE(none.has_value());
    CHECK_FALSE(none->has_value());
  }
  frames.feed(std::span(bytes).last(1U));
  const auto frame = frames.next();
  REQUIRE(frame.has_value());
  REQUIRE(frame->has_value());
  const TunnelFrame got = frame->value_or(TunnelFrame{});
  CHECK(got.kind == TUNNEL_KIND_DATA);
  CHECK(got.channel == 7U);
  CHECK(got.payload == bytesOf("hello"));
}

TEST_CASE("TunnelFrames: what the helper does not send is passed over") {
  TunnelFrames frames;
  frames.feed(TunnelFrames::encode(TUNNEL_KIND_OPEN, 1U));
  frames.feed(reply(TUNNEL_KIND_OPENED, 2U));
  const auto frame = frames.next();
  REQUIRE(frame.has_value());
  REQUIRE(frame->has_value());
  CHECK(frame->value_or(TunnelFrame{}).channel == 2U);
}

TEST_CASE("TunnelFrames: what is not a frame is refused") {
  TunnelFrames text;
  text.feed(bytesOf("Traceback (most recent call last):"));
  CHECK_FALSE(text.next().has_value());
  TunnelFrames noMessage;
  noMessage.feed(TunnelFrames::number(4U));
  noMessage.feed(bytesOf("abcd"));
  CHECK_FALSE(noMessage.next().has_value());
}

TEST_CASE("TunnelReactor: with the local source, all goes to the reactor") {
  Rig rig;
  rig.reactor->open(ADB, ports::AdbServer{});
  rig.reactor->send(ADB, bytesOf("x"));
  CHECK(rig.inner->opened == std::vector<uint32_t>{ADB.local});
  CHECK(rig.inner->passed == std::vector<std::string>{"x"});
  CHECK(rig.asked().empty());
}

TEST_CASE("TunnelReactor: a switch closes the open channels") {
  Rig rig;
  rig.reactor->open(ADB, ports::AdbServer{});
  rig.reactor->useAdb(true);
  CHECK(rig.inner->closed == std::vector<uint32_t>{ADB.local});
  CHECK(only<ports::Closed>(rig.take()).error.has_value());
  // Remote, and no helper yet.
  rig.reactor->open(ADB, ports::AdbServer{});
  CHECK(only<ports::Closed>(rig.take()).error.has_value());
  CHECK(rig.inner->opened.size() == 1U);
}

TEST_CASE("TunnelReactor: a write waits for the open, then goes in pieces") {
  Rig rig;
  rig.serve();
  rig.reactor->open(ADB, ports::AdbServer{});
  const uint32_t number = rig.asked().at(0).channel;
  rig.reactor->send(ADB, bytesOf(std::string(TunnelReactor::PIECE + 1U, 'a')));
  CHECK(rig.asked().empty());
  rig.fromHelper(reply(TUNNEL_KIND_OPENED, number));
  CHECK(std::holds_alternative<ports::Opened>(rig.sink.events.at(0)));
  std::vector<Request> requests = rig.asked();
  REQUIRE(requests.size() == 2U);
  CHECK(requests[0].kind == TUNNEL_KIND_RECEIVE);
  CHECK(requests[1].kind == TUNNEL_KIND_WRITE);
  CHECK(requests[1].payload.size() == TunnelReactor::PIECE);
  rig.sink.events.clear();
  rig.fromHelper(reply(TUNNEL_KIND_WRITTEN, number));
  requests = rig.asked();
  REQUIRE(requests.size() == 1U);
  CHECK(requests[0].payload.size() == 1U);
  CHECK(rig.sink.events.empty());
  rig.fromHelper(reply(TUNNEL_KIND_WRITTEN, number));
  CHECK(only<ports::Sent>(rig.take()).channel.local == ADB.local);
}

TEST_CASE("TunnelReactor: bytes come, and a paused channel asks for none") {
  Rig rig;
  rig.serve();
  const uint32_t number = rig.openAdb();
  static_cast<void>(rig.take());
  static_cast<void>(rig.asked());
  rig.reactor->pauseRead(ADB);
  // The receive that was open answers: its bytes wait.
  rig.fromHelper(reply(TUNNEL_KIND_DATA, number, "late"));
  CHECK(rig.take().empty());
  CHECK(rig.asked().empty());
  rig.reactor->resumeRead(ADB);
  CHECK(only<ports::Received>(rig.take()).bytes == bytesOf("late"));
  CHECK(rig.asked().at(0).kind == TUNNEL_KIND_RECEIVE);
  // No bytes: the connection ended.
  rig.fromHelper(reply(TUNNEL_KIND_DATA, number));
  CHECK_FALSE(rig.sink.events.empty());
  CHECK_FALSE(only<ports::Closed>(rig.sink.events).error.has_value());
}

TEST_CASE("TunnelReactor: a failure and a close by the owner") {
  Rig rig;
  rig.serve();
  const uint32_t number = rig.openAdb();
  static_cast<void>(rig.take());
  rig.fromHelper(reply(TUNNEL_KIND_FAILED, number, "no route"));
  CHECK(only<ports::Closed>(rig.sink.events)
            .error.value_or(base::Error{})
            .message == "no route");
  rig.sink.events.clear();
  const uint32_t second = rig.openAdb();
  static_cast<void>(rig.take());
  static_cast<void>(rig.asked());
  rig.reactor->close(ADB);
  CHECK(rig.asked() == std::vector<Request>{{TUNNEL_KIND_CLOSE, second, ""}});
  // A late reply says nothing.
  rig.fromHelper(reply(TUNNEL_KIND_DATA, second, "x"));
  CHECK(rig.take().empty());
}

TEST_CASE("TunnelReactor: the end of the helper closes its channels") {
  Rig rig;
  rig.serve();
  rig.openAdb();
  static_cast<void>(rig.take());
  SECTION("it ends by itself") {
    rig.inner->sink->deliver(ports::Closed{HELPER, std::nullopt, 1});
    const std::vector<ports::IoEvent> events = rig.take();
    // Its owner hears of the end too.
    CHECK(events.size() == 2U);
  }
  SECTION("its owner closes it") {
    rig.reactor->close(HELPER);
    CHECK(only<ports::Closed>(rig.take()).channel.local == ADB.local);
  }
  SECTION("it sends what is not a frame") {
    rig.fromHelper(bytesOf("Traceback (most recent call last):"));
    CHECK(only<ports::Closed>(rig.sink.events).channel.local == ADB.local);
    CHECK(rig.inner->inputsClosed == std::vector<uint32_t>{HELPER.local});
  }
}

TEST_CASE("TunnelReactor: the errors of the helper go to its owner") {
  Rig rig;
  rig.serve();
  rig.inner->sink->deliver(ports::Received{HELPER, bytesOf("oops"), true});
  CHECK(only<ports::Received>(rig.sink.events).errors);
}

TEST_CASE("TunnelReactor: hello goes first, and the status reaches the owner") {
  Rig rig;
  rig.reactor->useAdb(true);
  rig.reactor->serveAdbFrom(HELPER);
  CHECK(rig.asked() == std::vector<Request>{{TUNNEL_KIND_HELLO, 0U, ""}});
  for (const uint8_t state : {uint8_t{1}, uint8_t{0}}) {
    rig.sink.events.clear();
    rig.fromHelper(reply(TUNNEL_KIND_STATUS, 0U,
                         std::string(1U, static_cast<char>(state))));
    const auto& received = only<ports::Received>(rig.sink.events);
    CHECK(received.sourceStatus);
    CHECK(received.channel.local == HELPER.local);
    CHECK(received.bytes == std::vector<std::byte>{std::byte{state}});
  }
}

// A message of a mirror, as the app gives it, with any channel but 0.
std::vector<std::byte> messageOf(const TunnelKind i_kind) {
  flatbuffers::FlatBufferBuilder builder;
  if (i_kind == TUNNEL_KIND_MIRROR_SIZED) {
    const auto body = fb::CreateMirrorSized(builder, 800U, 1336U).Union();
    fb::FinishMessageBuffer(
        builder, fb::CreateMessage(builder, 9U, fb::Body::MirrorSized, body));
  } else {
    const auto body = fb::CreateRequestKeyFrame(builder).Union();
    fb::FinishMessageBuffer(
        builder,
        fb::CreateMessage(builder, 9U, fb::Body::RequestKeyFrame, body));
  }
  const auto bytes =
      std::as_bytes(std::span(builder.GetBufferPointer(), builder.GetSize()));
  return {bytes.begin(), bytes.end()};
}

// Opens the mirror's channel, and says its number.
uint32_t openMirror(Rig& o_rig) {
  static_cast<void>(o_rig.asked());
  o_rig.reactor->open(MIRROR, ports::MirrorHelper{});
  static_cast<void>(only<ports::Opened>(o_rig.take()));
  o_rig.reactor->send(MIRROR, messageOf(TUNNEL_KIND_REQUEST_KEY_FRAME));
  const std::vector<Request> asked = o_rig.asked();
  REQUIRE(asked.size() == 1U);
  CHECK(asked[0].kind == TUNNEL_KIND_REQUEST_KEY_FRAME);
  return asked[0].channel;
}

TEST_CASE("TunnelReactor: a helper of mirrors only, with the local adb") {
  Rig rig;
  rig.reactor->open(MIRROR, ports::MirrorHelper{});
  CHECK(only<ports::Closed>(rig.take()).error.has_value());

  rig.reactor->serveMirrorsFrom(HELPER);
  const std::vector<Request> hello = rig.asked();
  REQUIRE(hello.size() == 1U);
  CHECK(hello[0].kind == TUNNEL_KIND_HELLO);
  const uint32_t number = openMirror(rig);

  // Its messages come whole, and only those of its channel.
  rig.fromHelper(
      TunnelFrames::wrap(messageOf(TUNNEL_KIND_MIRROR_SIZED), number + 7U));
  CHECK(rig.take().empty());
  rig.fromHelper(
      TunnelFrames::wrap(messageOf(TUNNEL_KIND_MIRROR_SIZED), number));
  const auto events = rig.take();
  const auto& received = only<ports::Received>(events);
  CHECK(received.channel.local == MIRROR.local);
  const auto* const sized =
      fb::GetMessage(received.bytes.data())->body_as_MirrorSized();
  REQUIRE(sized != nullptr);
  CHECK(sized->height() == 1336U);

  // adb stays on this machine.
  rig.reactor->open(ADB, ports::AdbServer{});
  CHECK(rig.inner->opened == std::vector<uint32_t>{ADB.local});

  rig.reactor->close(MIRROR);
  CHECK(rig.asked() == std::vector<Request>{{TUNNEL_KIND_CLOSE, number, {}}});
  rig.fromHelper(
      TunnelFrames::wrap(messageOf(TUNNEL_KIND_MIRROR_SIZED), number));
  CHECK(rig.take().empty());
}

TEST_CASE("TunnelReactor: one helper for adb and the mirrors") {
  Rig rig;
  rig.serve();
  rig.reactor->serveMirrorsFrom(HELPER);
  CHECK(rig.asked().empty());  // it had its hello
  const uint32_t adb = rig.openAdb();
  static_cast<void>(rig.take());
  const uint32_t mirror = openMirror(rig);
  CHECK(mirror != adb);

  SECTION("their messages do not mix") {
    std::vector<std::byte> bytes = reply(TUNNEL_KIND_DATA, adb, "one");
    const auto sized =
        TunnelFrames::wrap(messageOf(TUNNEL_KIND_MIRROR_SIZED), mirror);
    bytes.insert(bytes.end(), sized.begin(), sized.end());
    rig.fromHelper(std::move(bytes));
    const auto events = rig.take();
    REQUIRE(events.size() == 2U);
    CHECK(std::get<ports::Received>(events[0]).channel.local == ADB.local);
    CHECK(std::get<ports::Received>(events[1]).channel.local == MIRROR.local);
  }
  SECTION("a change of the adb source keeps the mirror") {
    rig.reactor->useAdb(false);
    CHECK(rig.asked() == std::vector<Request>{{TUNNEL_KIND_CLOSE, adb, {}}});
    CHECK(only<ports::Closed>(rig.take()).channel.local == ADB.local);
    rig.fromHelper(
        TunnelFrames::wrap(messageOf(TUNNEL_KIND_MIRROR_SIZED), mirror));
    CHECK(only<ports::Received>(rig.take()).channel.local == MIRROR.local);
  }
  SECTION("a change of the mirror source keeps adb") {
    rig.reactor->serveMirrorsFrom(std::nullopt);
    CHECK(rig.asked() == std::vector<Request>{{TUNNEL_KIND_CLOSE, mirror, {}}});
    CHECK(only<ports::Closed>(rig.take()).channel.local == MIRROR.local);
    rig.fromHelper(reply(TUNNEL_KIND_DATA, adb, "one"));
    CHECK(only<ports::Received>(rig.take()).channel.local == ADB.local);
  }
  SECTION("its end closes both") {
    rig.inner->sink->deliver(ports::Closed{HELPER, std::nullopt, 0});
    CHECK(rig.take().size() == 3U);  // its own end, too
    rig.reactor->open(MIRROR, ports::MirrorHelper{});
    CHECK(only<ports::Closed>(rig.take()).error.has_value());
  }
}

TEST_CASE("TunnelReactor: a helper for each of adb and the mirrors") {
  Rig rig;
  rig.serve();
  rig.reactor->serveMirrorsFrom(OTHER_HELPER);
  CHECK(rig.inner->toOther == 1U);  // the hello
  const uint32_t adb = rig.openAdb();
  static_cast<void>(rig.take());
  rig.reactor->open(MIRROR, ports::MirrorHelper{});
  static_cast<void>(rig.take());
  rig.reactor->send(MIRROR, messageOf(TUNNEL_KIND_REQUEST_KEY_FRAME));
  CHECK(rig.inner->toOther == 2U);

  // A helper has no say over the channels of the other one.
  rig.inner->sink->deliver(
      ports::Received{OTHER_HELPER, reply(TUNNEL_KIND_DATA, adb, "one")});
  CHECK(rig.take().empty());
  rig.reactor->close(OTHER_HELPER);
  CHECK(only<ports::Closed>(rig.take()).channel.local == MIRROR.local);
  rig.fromHelper(reply(TUNNEL_KIND_DATA, adb, "one"));
  CHECK(only<ports::Received>(rig.take()).channel.local == ADB.local);
}

}  // namespace iv::platform
