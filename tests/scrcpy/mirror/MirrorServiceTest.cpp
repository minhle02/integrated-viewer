#include <algorithm>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

#include "FakeDevice.h"
#include "iv/scrcpy/core/ControlCodec.h"
#include "iv/scrcpy/core/ServerArgs.h"
#include "iv/scrcpy/core/StreamIntro.h"
#include "iv/scrcpy/mirror/MirrorService.h"

namespace iv::scrcpy {
namespace {

constexpr std::chrono::seconds PATIENCE{10};
constexpr MirrorTimes TIMES{
    std::chrono::milliseconds(1), std::chrono::milliseconds(2000),
    std::chrono::milliseconds(2000), std::chrono::milliseconds(1000),
    std::chrono::milliseconds(50)};

// The video channel's start: the dummy byte, the name and the codec.
std::string intro() {
  std::string bytes(1U, '\0');
  std::string name = "SM-X133";
  name.resize(64U, '\0');
  bytes += name;
  for (const uint32_t shift : {24U, 16U, 8U, 0U}) {
    bytes.push_back(
        static_cast<char>((StreamIntro::CODEC_H264 >> shift) & 0xFFU));
  }
  return bytes;
}

// A session packet: bit 63, then the width and the height.
std::string session(const uint32_t i_width, const uint32_t i_height) {
  std::string bytes(12U, '\0');
  bytes[0] = static_cast<char>(0x80);
  for (size_t index = 0U; index < 4U; ++index) {
    const uint32_t shift = 24U - 8U * static_cast<uint32_t>(index);
    bytes[4U + index] = static_cast<char>((i_width >> shift) & 0xFFU);
    bytes[8U + index] = static_cast<char>((i_height >> shift) & 0xFFU);
  }
  return bytes;
}

// The start of a mirror: the intro, and the first size.
std::string begin(const uint32_t i_width, const uint32_t i_height) {
  return intro() + session(i_width, i_height);
}

constexpr uint64_t CONFIG = uint64_t{1} << 62U;
constexpr uint64_t KEY = uint64_t{1} << 61U;

std::string packet(const uint64_t i_flags, const uint64_t i_pts,
                   const std::string& i_payload) {
  std::string bytes;
  const uint64_t first = i_flags | i_pts;
  for (const uint32_t shift : {56U, 48U, 40U, 32U, 24U, 16U, 8U, 0U}) {
    bytes.push_back(static_cast<char>((first >> shift) & 0xFFU));
  }
  const auto size = static_cast<uint32_t>(i_payload.size());
  for (const uint32_t shift : {24U, 16U, 8U, 0U}) {
    bytes.push_back(static_cast<char>((size >> shift) & 0xFFU));
  }
  return bytes + i_payload;
}

// The words of the error of an event, none if there is none.
template <class Event>
std::string messageOf(const Event* const i_event) {
  return i_event != nullptr && i_event->error ? i_event->error->message
                                              : std::string();
}

// The SPS of an x264 stream of 1920x1080, High 4.0, and a PPS.
std::string config() {
  const std::vector<uint8_t> sps = {
      0,    0,    0,    1,    0x67, 0x64, 0x00, 0x28, 0xAC, 0xD9, 0x40,
      0x78, 0x02, 0x27, 0xE5, 0xC0, 0x44, 0x00, 0x00, 0x03, 0x00, 0x04,
      0x00, 0x00, 0x03, 0x00, 0xF0, 0x3C, 0x60, 0xC6, 0x58};
  const std::vector<uint8_t> pps = {0,    0,    0,    1,    0x68,
                                    0xEB, 0xE3, 0xCB, 0x22, 0xC0};
  std::string bytes(sps.begin(), sps.end());
  bytes.append(pps.begin(), pps.end());
  return bytes;
}

// The events of a service, as they are told.
class Events {
 public:
  explicit Events(Mirror& o_mirror) : m_mirror(o_mirror) {}

  // Waits until i_done is true of the events so far.
  template <class Done>
  bool waitFor(const Done& i_done) {
    const auto limit = std::chrono::steady_clock::now() + PATIENCE;
    while (std::chrono::steady_clock::now() < limit) {
      for (MirrorEvent& event : m_mirror.drain()) {
        m_all.push_back(std::move(event));
      }
      if (i_done(m_all)) {
        return true;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
  }

  template <class Event>
  bool waitForEvent(const size_t i_count = 1U) {
    return waitFor([i_count](const std::vector<MirrorEvent>& i_all) {
      return count<Event>(i_all) >= i_count;
    });
  }

  template <class Event>
  static size_t count(const std::vector<MirrorEvent>& i_all) {
    return static_cast<size_t>(
        std::ranges::count_if(i_all, [](const MirrorEvent& i_event) {
          return std::holds_alternative<Event>(i_event);
        }));
  }

  // The i-th event of that kind.
  template <class Event>
  const Event* at(const size_t i_index = 0U) const {
    size_t seen = 0U;
    for (const MirrorEvent& event : m_all) {
      if (const auto* const one = std::get_if<Event>(&event)) {
        if (seen++ == i_index) {
          return one;
        }
      }
    }
    return nullptr;
  }

  const std::vector<MirrorEvent>& all() const { return m_all; }

 private:
  Mirror& m_mirror;
  std::vector<MirrorEvent> m_all;
};

MirrorRequest request(const uint64_t i_ticket) {
  MirrorRequest request;
  request.serial = "R1";
  request.ticket = i_ticket;
  return request;
}

// Waits until the channel has i_size bytes written.
bool waitWritten(FakeChannel& o_channel, const size_t i_size) {
  const auto limit = std::chrono::steady_clock::now() + PATIENCE;
  while (std::chrono::steady_clock::now() < limit) {
    if (o_channel.written().size() >= i_size) {
      return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return false;
}

std::string text(const std::vector<std::byte>& i_bytes) {
  std::string out;
  for (const std::byte byte : i_bytes) {
    out.push_back(static_cast<char>(byte));
  }
  return out;
}

// A mirror that has started: the video has its intro.
struct Running {
  FakeLink link;
  FakeSink sink;
  std::atomic<uint32_t> wakes = 0U;
  std::unique_ptr<MirrorService> service;
  std::unique_ptr<Events> events;

  Running(const uint32_t i_width, const uint32_t i_height) {
    service = std::make_unique<MirrorService>(
        link, &sink, std::vector<std::byte>(90U, std::byte{1}),
        [this] { ++wakes; }, TIMES);
    events = std::make_unique<Events>(*service);
    service->start(request(1U));
    link.channel(0U)->feed(begin(i_width, i_height));
  }
};

}  // namespace

TEST_CASE("MirrorService: a start copies the server, starts it and connects") {
  Running run(800U, 1340U);
  REQUIRE(run.events->waitForEvent<Started>());

  const auto* const first = run.events->at<PhaseChanged>(0U);
  const auto* const second = run.events->at<PhaseChanged>(1U);
  REQUIRE(first != nullptr);
  REQUIRE(second != nullptr);
  CHECK(first->step == MIRROR_STEP_PUSHING);
  CHECK(second->step == MIRROR_STEP_STARTING);
  const auto* const started = run.events->at<Started>();
  CHECK(started->ticket == 1U);
  CHECK(started->deviceName == "SM-X133");
  CHECK(started->width == 800U);
  CHECK(started->height == 1340U);
  CHECK(run.wakes > 0U);

  CHECK(run.link.pushes() ==
        std::vector<std::string>{"R1 90 /data/local/tmp/iv-scrcpy-server.jar"});
  const auto commands = run.link.commands();
  REQUIRE(commands.size() == 1U);
  CHECK(commands[0].find(" scid=") != std::string::npos);
  CHECK(commands[0].find(" display_id=0 ") != std::string::npos);
  // Both channels connect to the socket that the command names.
  const auto sockets = run.link.sockets();
  REQUIRE(sockets.size() == 2U);
  CHECK(sockets[0] == sockets[1]);
  CHECK(commands[0].find(sockets[0].substr(7U)) != std::string::npos);
}

TEST_CASE("MirrorService: the first packet is the config and the key frame") {
  Running run(1920U, 1080U);
  const auto video = run.link.channel(0U);
  video->feed(packet(CONFIG, 0U, config()));
  video->feed(packet(KEY, 1000U, "KEY"));
  video->feed(packet(0U, 2000U, "FRAME"));

  REQUIRE(run.events->waitFor(
      [&](const auto&) { return run.sink.packets().size() >= 2U; }));
  const auto packets = run.sink.packets();
  CHECK(text(packets[0].bytes) == config() + "KEY");
  CHECK(packets[0].isKeyFrame);
  CHECK(packets[0].pts == 1000U);
  CHECK(packets[0].codec == "avc1.640028");
  CHECK(packets[0].width == 1920U);
  CHECK(packets[0].height == 1080U);
  CHECK(text(packets[1].bytes) == "FRAME");
  CHECK_FALSE(packets[1].isKeyFrame);
  // The size is the first session packet's: no news of a new size, though the
  // SPS says the same.
  CHECK(run.events->at<VideoSized>() == nullptr);
}

TEST_CASE("MirrorService: a session packet of a new size tells the new size") {
  Running run(800U, 1340U);
  const auto video = run.link.channel(0U);
  // A rotation: the session packet, then the config and the key frame.
  video->feed(session(1340U, 800U));
  video->feed(packet(CONFIG, 0U, config()));
  video->feed(packet(KEY, 1000U, "KEY"));

  REQUIRE(run.events->waitForEvent<VideoSized>());
  const auto* const sized = run.events->at<VideoSized>();
  CHECK(sized->ticket == 1U);
  CHECK(sized->width == 1340U);
  CHECK(sized->height == 800U);
  REQUIRE(run.events->waitFor(
      [&](const auto&) { return !run.sink.packets().empty(); }));
  CHECK(run.sink.packets()[0].width == 1340U);
  CHECK(run.sink.packets()[0].height == 800U);
}

TEST_CASE("MirrorService: a session packet of the same size tells nothing") {
  Running run(800U, 1340U);
  const auto video = run.link.channel(0U);
  video->feed(session(800U, 1340U));
  video->feed(packet(KEY, 1000U, "KEY"));
  REQUIRE(run.events->waitFor(
      [&](const auto&) { return !run.sink.packets().empty(); }));
  CHECK(run.events->at<VideoSized>() == nullptr);
}

TEST_CASE(
    "MirrorService: a packet before the first session packet is an error") {
  FakeLink link;
  FakeSink sink;
  MirrorService service(link, &sink, {}, [] {}, TIMES);
  Events events(service);
  service.start(request(1U));
  link.channel(0U)->feed(intro() + packet(KEY, 1U, "KEY"));

  REQUIRE(events.waitForEvent<Stopped>());
  CHECK(messageOf(events.at<Stopped>()) ==
        "unexpected packet (not a session header)");
  CHECK(events.at<Started>() == nullptr);
}

TEST_CASE("MirrorService: packets cut in pieces arrive whole") {
  Running run(1920U, 1080U);
  const auto video = run.link.channel(0U);
  const std::string bytes =
      packet(CONFIG, 0U, config()) + packet(KEY, 1000U, "KEY");
  for (size_t at = 0U; at < bytes.size(); at += 7U) {
    video->feed(bytes.substr(at, 7U));
  }
  REQUIRE(run.events->waitFor(
      [&](const auto&) { return !run.sink.packets().empty(); }));
  CHECK(text(run.sink.packets()[0].bytes) == config() + "KEY");
}

TEST_CASE("MirrorService: a connect that is refused is tried again") {
  FakeLink link;
  link.refusals = 3U;
  FakeSink sink;
  MirrorService service(link, &sink, {}, [] {}, TIMES);
  Events events(service);
  service.start(request(1U));
  link.channel(0U)->feed(begin(800U, 1340U));
  REQUIRE(events.waitForEvent<Started>());
  CHECK(link.connects() == 5U);  // 3 refused, the video, the control
}

TEST_CASE("MirrorService: a server that fails to start gives its error") {
  FakeLink link;
  link.refuseAll = true;
  FakeSink sink;
  MirrorService service(link, &sink, {}, [] {}, TIMES);
  Events events(service);
  service.start(request(4U));
  const auto shell = link.shell(0U);
  REQUIRE(shell != nullptr);
  shell->feed(
      "[server] INFO: scrcpy 4.1\n[server] ERROR: Could not open video "
      "stream\n");
  shell->close();

  REQUIRE(events.waitForEvent<Stopped>());
  const auto* const stopped = events.at<Stopped>();
  CHECK(stopped->ticket == 4U);
  CHECK(messageOf(stopped) == "Could not open video stream");
  CHECK(events.at<Started>() == nullptr);
}

TEST_CASE("MirrorService: a server that does not start in time is an error") {
  FakeLink link;
  link.refuseAll = true;
  FakeSink sink;
  MirrorTimes times = TIMES;
  times.connectLimit = std::chrono::milliseconds(30);
  MirrorService service(link, &sink, {}, [] {}, times);
  Events events(service);
  service.start(request(1U));

  REQUIRE(events.waitForEvent<Stopped>());
  CHECK(messageOf(events.at<Stopped>())
            .starts_with("the server did not start in time"));
}

TEST_CASE("MirrorService: a refused copy ends the mirror with the reason") {
  FakeLink link;
  link.pushError = base::Error{base::ERROR_CODE_IO, "no room on the device"};
  FakeSink sink;
  MirrorService service(link, &sink, {}, [] {}, TIMES);
  Events events(service);
  service.start(request(1U));

  REQUIRE(events.waitForEvent<Stopped>());
  CHECK(messageOf(events.at<Stopped>()) == "no room on the device");
  CHECK(link.commands().empty());
}

TEST_CASE("MirrorService: a device that goes away ends the mirror") {
  Running run(800U, 1340U);
  REQUIRE(run.events->waitForEvent<Started>());
  run.link.channel(0U)->close();

  REQUIRE(run.events->waitForEvent<Stopped>());
  const auto* const stopped = run.events->at<Stopped>();
  CHECK(messageOf(stopped) == "the connection to the device ended");
  CHECK(run.sink.resets() == 1U);
  // Everything is let go, so that the server ends.
  CHECK(run.link.shell(0U)->isCancelled());
  CHECK(run.link.channel(1U)->isCancelled());
}

TEST_CASE("MirrorService: the error that the server wrote wins when it ends") {
  Running run(800U, 1340U);
  REQUIRE(run.events->waitForEvent<Started>());
  run.link.shell(0U)->feed("[server] ERROR: Display is gone\n");
  run.link.shell(0U)->close();
  run.link.channel(0U)->close();

  REQUIRE(run.events->waitForEvent<Stopped>());
  CHECK(messageOf(run.events->at<Stopped>()) == "Display is gone");
}

TEST_CASE("MirrorService: a sink that cannot read the video ends the mirror") {
  Running run(1920U, 1080U);
  run.sink.failure = base::Error{base::ERROR_CODE_IO, "the decoder failed"};
  run.link.channel(0U)->feed(packet(CONFIG, 0U, config()));
  run.link.channel(0U)->feed(packet(KEY, 1U, "KEY"));

  REQUIRE(run.events->waitForEvent<Stopped>());
  CHECK(messageOf(run.events->at<Stopped>()) == "the decoder failed");
}

TEST_CASE("MirrorService: a start without a sink says the decoder is missing") {
  FakeLink link;
  MirrorService service(link, nullptr, {}, [] {}, TIMES);
  Events events(service);
  service.start(request(9U));

  REQUIRE(events.waitForEvent<Stopped>());
  CHECK(events.at<Stopped>()->ticket == 9U);
  CHECK(messageOf(events.at<Stopped>()) == "the video decoder is missing");
  CHECK(link.pushes().empty());
}

TEST_CASE("MirrorService: a stop during the copy ends it without an error") {
  FakeLink link;
  link.holdPush = true;
  FakeSink sink;
  MirrorService service(link, &sink, {}, [] {}, TIMES);
  Events events(service);
  service.start(request(1U));
  REQUIRE(events.waitForEvent<PhaseChanged>());
  service.stop();
  link.releasePush();

  REQUIRE(events.waitForEvent<Stopped>());
  CHECK_FALSE(events.at<Stopped>()->error.has_value());
  CHECK(link.commands().empty());
}

TEST_CASE(
    "MirrorService: a stop while the server starts ends without an error") {
  FakeLink link;
  link.refuseAll = true;
  FakeSink sink;
  MirrorService service(link, &sink, {}, [] {}, TIMES);
  Events events(service);
  service.start(request(1U));
  REQUIRE(events.waitForEvent<PhaseChanged>(2U));
  service.stop();

  REQUIRE(events.waitForEvent<Stopped>());
  CHECK_FALSE(events.at<Stopped>()->error.has_value());
  CHECK(link.shell(0U)->isCancelled());
}

TEST_CASE("MirrorService: a stop of a running mirror cancels everything") {
  Running run(800U, 1340U);
  REQUIRE(run.events->waitForEvent<Started>());
  run.service->stop();

  REQUIRE(run.events->waitForEvent<Stopped>());
  CHECK_FALSE(run.events->at<Stopped>()->error.has_value());
  CHECK(run.link.shell(0U)->isCancelled());
  CHECK(run.link.channel(0U)->isCancelled());
  CHECK(run.link.channel(1U)->isCancelled());
  CHECK(run.sink.resets() == 1U);
}

TEST_CASE(
    "MirrorService: control messages are written to the control channel") {
  Running run(800U, 1340U);
  REQUIRE(run.events->waitForEvent<Started>());
  const Touch down{TOUCH_ACTION_DOWN, 10U, 20U, 800U, 1340U};
  const Touch up{TOUCH_ACTION_UP, 11U, 21U, 800U, 1340U};
  run.service->send(down);
  run.service->send(up);

  const std::string expected =
      text(ControlCodec::encode(down)) + text(ControlCodec::encode(up));
  REQUIRE(waitWritten(*run.link.channel(1U), expected.size()));
  CHECK(run.link.channel(1U)->written() == expected);
  // Nothing goes to the video channel.
  CHECK(run.link.channel(0U)->written().empty());
}

TEST_CASE("MirrorService: a message sent before a stop is written first") {
  Running run(800U, 1340U);
  REQUIRE(run.events->waitForEvent<Started>());
  const Touch up{TOUCH_ACTION_UP, 11U, 21U, 800U, 1340U};
  run.service->send(up);
  run.service->stop();

  REQUIRE(run.events->waitForEvent<Stopped>());
  CHECK(run.link.channel(1U)->written() == text(ControlCodec::encode(up)));
}

TEST_CASE("MirrorService: a message with no mirror running is dropped") {
  FakeLink link;
  FakeSink sink;
  MirrorService service(link, &sink, {}, [] {}, TIMES);
  service.send(Touch{TOUCH_ACTION_UP, 1U, 1U, 10U, 10U});
  CHECK(service.drain().empty());
}

TEST_CASE("MirrorService: a new start ends the mirror before it") {
  Running run(800U, 1340U);
  REQUIRE(run.events->waitForEvent<Started>());
  run.service->start(request(2U));
  run.link.channel(2U)->feed(begin(1920U, 1080U));

  REQUIRE(run.events->waitForEvent<Started>(2U));
  const auto* const old = run.events->at<Stopped>();
  REQUIRE(old != nullptr);
  CHECK(old->ticket == 1U);
  CHECK_FALSE(old->error.has_value());
  CHECK(run.events->at<Started>(1U)->ticket == 2U);
  CHECK(run.events->at<Started>(1U)->width == 1920U);
  // The first mirror is over before the second one began.
  size_t stoppedAt = 0U;
  size_t secondAt = 0U;
  for (size_t index = 0U; index < run.events->all().size(); ++index) {
    const MirrorEvent& event = run.events->all()[index];
    if (std::holds_alternative<Stopped>(event)) {
      stoppedAt = index;
    }
    if (const auto* const phase = std::get_if<PhaseChanged>(&event);
        phase != nullptr && phase->ticket == 2U && secondAt == 0U) {
      secondAt = index;
    }
  }
  CHECK(stoppedAt < secondAt);
  CHECK(run.link.pushes().size() == 2U);
}

TEST_CASE("MirrorService: the displays are listed with the shell command") {
  FakeLink link;
  FakeSink sink;
  MirrorService service(link, &sink, std::vector<std::byte>(5U), [] {}, TIMES);
  Events events(service);
  service.listDisplays("R1", 7U);
  const auto shell = link.shell(0U);
  REQUIRE(shell != nullptr);
  shell->feed(
      "  Display 0:\n"
      "    mDisplayId=0\n"
      "    mPrimaryDisplayDevice=Built-in Screen\n"
      "    mBaseDisplayInfo=DisplayInfo{\"Built-in Screen\", real 1920 x "
      "1200}\n");
  shell->close();

  REQUIRE(events.waitForEvent<DisplaysListed>());
  const auto* const listed = events.at<DisplaysListed>();
  CHECK(listed->ticket == 7U);
  CHECK_FALSE(listed->error.has_value());
  CHECK(listed->displays ==
        std::vector<Display>{{0U, 1920U, 1200U, "Built-in Screen"}});
  CHECK(link.commands() == std::vector<std::string>{"dumpsys display"});
  // The server is not needed: nothing is copied.
  CHECK(link.pushes().empty());
}

TEST_CASE("MirrorService: a listing with no display is an error") {
  FakeLink link;
  FakeSink sink;
  MirrorService service(link, &sink, {}, [] {}, TIMES);
  Events events(service);
  service.listDisplays("R1", 3U);
  link.shell(0U)->feed("nothing useful\n");
  link.shell(0U)->close();

  REQUIRE(events.waitForEvent<DisplaysListed>());
  CHECK(messageOf(events.at<DisplaysListed>()) ==
        "the device lists no displays");
}

TEST_CASE("MirrorService: shell commands run one after the other") {
  FakeLink link;
  FakeSink sink;
  MirrorService service(link, &sink, {}, [] {}, TIMES);
  service.shell("R1", "first");
  service.shell("R1", "second");
  service.shell("R1", "third");
  // The second starts only when the first has ended.
  const auto one = link.shell(0U);
  REQUIRE(one != nullptr);
  CHECK(link.commands() == std::vector<std::string>{"first"});
  one->feed("done\n");
  one->close();
  const auto two = link.shell(1U);
  REQUIRE(two != nullptr);
  CHECK(link.commands() == std::vector<std::string>{"first", "second"});
  two->close();
  const auto three = link.shell(2U);
  REQUIRE(three != nullptr);
  three->close();
  CHECK(link.commands() ==
        std::vector<std::string>{"first", "second", "third"});
}

TEST_CASE("MirrorService: exec tells what the command wrote, with its ticket") {
  FakeLink link;
  FakeSink sink;
  MirrorService service(link, &sink, {}, [] {}, TIMES);
  Events events(service);
  service.exec("R1", "getprop a", 5U);
  const auto shell = link.shell(0U);
  REQUIRE(shell != nullptr);
  shell->feed("hel");
  shell->feed("lo\n");
  shell->close();
  REQUIRE(events.waitForEvent<ShellDone>());
  const auto* const done = events.at<ShellDone>();
  CHECK(done->ticket == 5U);
  CHECK(done->status == SHELL_STATUS_OK);
  CHECK(done->output == "hello\n");
  CHECK(link.commands() == std::vector<std::string>{"getprop a"});
}

TEST_CASE("MirrorService: exec that is too slow ends with a timeout") {
  FakeLink link;
  FakeSink sink;
  MirrorTimes times = TIMES;
  times.execLimit = std::chrono::milliseconds(100);
  MirrorService service(link, &sink, {}, [] {}, times);
  Events events(service);
  const auto started = std::chrono::steady_clock::now();
  service.exec("R1", "sleep 5", 6U);
  const auto shell = link.shell(0U);
  REQUIRE(shell != nullptr);
  shell->feed("part");  // it never ends
  REQUIRE(events.waitForEvent<ShellDone>());
  const auto* const done = events.at<ShellDone>();
  CHECK(done->ticket == 6U);
  CHECK(done->status == SHELL_STATUS_TIMEOUT);
  CHECK(done->output.empty());
  CHECK(shell->isCancelled());
  CHECK(std::chrono::steady_clock::now() - started < std::chrono::seconds(5));
}

TEST_CASE("MirrorService: the time of exec counts from its start, not its call") {
  FakeLink link;
  FakeSink sink;
  MirrorTimes times = TIMES;
  times.execLimit = std::chrono::milliseconds(300);
  MirrorService service(link, &sink, {}, [] {}, times);
  Events events(service);
  service.shell("R1", "first");
  service.exec("R1", "second", 8U);
  const auto one = link.shell(0U);
  REQUIRE(one != nullptr);
  // The first command holds the queue for longer than the limit of exec.
  std::this_thread::sleep_for(std::chrono::milliseconds(450));
  CHECK(link.commands() == std::vector<std::string>{"first"});
  one->close();
  const auto two = link.shell(1U);
  REQUIRE(two != nullptr);
  two->feed("ok");
  two->close();
  REQUIRE(events.waitForEvent<ShellDone>());
  CHECK(events.at<ShellDone>()->status == SHELL_STATUS_OK);
  CHECK(events.at<ShellDone>()->output == "ok");
}

TEST_CASE("MirrorService: a long output of exec is cut") {
  FakeLink link;
  FakeSink sink;
  MirrorService service(link, &sink, {}, [] {}, TIMES);
  Events events(service);
  service.exec("R1", "cat big", 9U);
  const auto shell = link.shell(0U);
  REQUIRE(shell != nullptr);
  shell->feed(std::string(70U << 10U, 'x'));
  REQUIRE(events.waitForEvent<ShellDone>());
  const auto* const done = events.at<ShellDone>();
  CHECK(done->status == SHELL_STATUS_OK);
  CHECK(done->output.size() == size_t{64} << 10U);
}

TEST_CASE("MirrorService: a stop while a shell command runs ends it") {
  FakeLink link;
  FakeSink sink;
  auto service = std::make_unique<MirrorService>(
      link, &sink, std::vector<std::byte>{}, [] {}, TIMES);
  service->shell("R1", "running");
  service->shell("R1", "queued");
  const auto running = link.shell(0U);
  REQUIRE(running != nullptr);
  service.reset();  // joins its threads
  CHECK(running->isCancelled());
  // The queued command never ran.
  CHECK(link.commands() == std::vector<std::string>{"running"});
}

TEST_CASE("MirrorService: the destructor ends a mirror that runs") {
  auto run = std::make_unique<Running>(800U, 1340U);
  REQUIRE(run->events->waitForEvent<Started>());
  run->service.reset();  // joins its threads
  CHECK(run->link.shell(0U)->isCancelled());
}

}  // namespace iv::scrcpy
