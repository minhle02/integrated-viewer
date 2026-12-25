// The hub of the mirrors alone, with no loop: the test gives the events of the
// channels and the timers, and looks at what the hub asks for and tells. The
// tasks of the hub run at once, or wait until the test lets them run.
// MirrorServiceTest checks the hub on a router.

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <format>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "iv/adb/ServiceName.h"
#include "iv/adb/ShellPacket.h"
#include "iv/adb/SyncPush.h"
#include "iv/base/ByteSource.h"
#include "iv/base/Error.h"
#include "iv/io/Effect.h"
#include "iv/io/Reply.h"
#include "iv/mvu/Overloaded.h"
#include "iv/ports/Executor.h"
#include "iv/ports/VideoSink.h"
#include "iv/scrcpy/core/ControlCodec.h"
#include "iv/scrcpy/core/ServerArgs.h"
#include "iv/scrcpy/core/StreamIntro.h"
#include "iv/scrcpy/mirror/MirrorHubUpdate.h"

namespace iv::scrcpy {
namespace {

using Hub = MirrorHubUpdate;
using Out = Hub::Out;

constexpr uint32_t MIRROR = 1U;
constexpr uint32_t OTHER = 2U;
constexpr uint32_t STREAM = 5U;
constexpr uint32_t SCID = 0x1234ABCDU;
constexpr uint32_t MODIFIED = 1700000000U;
constexpr uint64_t TICKET = 1U;
constexpr size_t SERVER_SIZE = 90U;
constexpr uint64_t CONFIG = uint64_t{1} << 62U;
constexpr uint64_t KEY = uint64_t{1} << 61U;
constexpr uint8_t RESET_VIDEO = 17U;

// The size of a video.
struct PictureSize {
  uint32_t width = 0U;
  uint32_t height = 0U;
};
constexpr PictureSize PORTRAIT{800U, 1340U};
constexpr PictureSize TURNED{1340U, 800U};
constexpr PictureSize WIDE{1920U, 1080U};
constexpr PictureSize SMALL{10U, 10U};
constexpr uint32_t FILE_MODE = 0755U;
constexpr const char* TARGET_PATH = "/data/local/tmp/plugin.bin";

std::vector<std::byte> bytesOf(const std::string_view i_text) {
  std::vector<std::byte> bytes;
  for (const char letter : i_text) {
    bytes.push_back(static_cast<std::byte>(letter));
  }
  return bytes;
}

std::string textOf(const std::vector<std::byte>& i_bytes) {
  std::string text;
  for (const std::byte byte : i_bytes) {
    text.push_back(static_cast<char>(byte));
  }
  return text;
}

// A request to the adb server: its length in hex, then the text. An answer
// that has a length looks the same.
std::string request(const std::string_view i_text) {
  return std::format("{:04x}{}", i_text.size(), i_text);
}

std::string refusal(const std::string_view i_reason) {
  return std::format("FAIL{:04x}{}", i_reason.size(), i_reason);
}

// The answer of the device to a copy that went well.
std::string syncOkay() { return std::string("OKAY\0\0\0\0", 8U); }

std::string syncFail(const std::string_view i_reason) {
  std::string text = "FAIL";
  text.push_back(static_cast<char>(i_reason.size()));
  text.append(3U, '\0');
  return text + std::string(i_reason);
}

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
std::string session(const PictureSize i_size) {
  std::string bytes(12U, '\0');
  bytes[0] = static_cast<char>(0x80);
  for (size_t index = 0U; index < 4U; ++index) {
    const uint32_t shift = 24U - 8U * static_cast<uint32_t>(index);
    bytes[4U + index] = static_cast<char>((i_size.width >> shift) & 0xFFU);
    bytes[8U + index] = static_cast<char>((i_size.height >> shift) & 0xFFU);
  }
  return bytes;
}

// The start of a mirror: the intro, and the first size.
std::string begin(const PictureSize i_size) {
  return intro() + session(i_size);
}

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

// A packet of shell protocol 2.
std::string shellPacket(const adb::ShellPacketId i_id,
                        const std::string_view i_text) {
  return textOf(adb::ShellPacket::encode(i_id, bytesOf(i_text)));
}

MirrorTimes times() {
  MirrorTimes out;
  out.retryPause = std::chrono::milliseconds(7);
  out.connectLimit = std::chrono::milliseconds(2000);
  out.listLimit = std::chrono::milliseconds(2100);
  out.controlWrite = std::chrono::milliseconds(1000);
  out.logGrace = std::chrono::milliseconds(50);
  out.shellLimit = std::chrono::milliseconds(3000);
  out.streamWrite = std::chrono::milliseconds(4000);
  out.copyLimit = std::chrono::milliseconds(5000);
  out.reply = std::chrono::milliseconds(6000);
  return out;
}

MirrorRequest requestOf(const uint64_t i_ticket) {
  MirrorRequest out;
  out.serial = "R1";
  out.ticket = i_ticket;
  return out;
}

template <class Event>
std::string messageOf(const Event* const i_event) {
  return i_event != nullptr && i_event->error ? i_event->error->message
                                              : std::string();
}

// A decoder that keeps what it is given.
class FakeDecoder final : public ports::VideoSink {
 public:
  std::expected<void, base::Error> push(ports::VideoPacket i_packet) override {
    if (failure) {
      return std::unexpected(*failure);
    }
    packets.push_back(std::move(i_packet));
    return {};
  }
  void reset() override { ++resets; }

  std::vector<ports::VideoPacket> packets;
  uint32_t resets = 0U;
  std::optional<base::Error> failure;
};

// What the tasks post, until the test gives it to the hub.
class Mailbox final : public io::ReplyTarget<MirrorHubMsg> {
 public:
  void post(MirrorHubMsg i_msg) override {
    messages.push_back(std::move(i_msg));
  }

  std::deque<MirrorHubMsg> messages;
};

// A file that says it has bytes, and gives none.
class BrokenSource final : public base::ByteSource {
 public:
  uint64_t size() const override { return 5U; }
  size_t read(const uint64_t /*i_offset*/,
              const std::span<std::byte> /*o_buffer*/) const override {
    return 0U;
  }
};

// One hub, and what its steps gave since the last clear.
class Rig {
 public:
  Rig()
      : m_mailbox(std::make_shared<Mailbox>()),
        m_state(Hub::initial(io::Reply<MirrorHubMsg>(m_mailbox),
                             std::vector<std::byte>(SERVER_SIZE, std::byte{1}),
                             times())) {
    *this << HubJoin{MIRROR, &decoder};
  }

  Rig& operator<<(MirrorHubMsg i_msg) {
    step(std::move(i_msg));
    return settle();
  }

  // Gives the hub what the tasks posted, until nothing is left.
  Rig& settle() {
    while (!m_mailbox->messages.empty()) {
      MirrorHubMsg next = std::move(m_mailbox->messages.front());
      m_mailbox->messages.pop_front();
      step(std::move(next));
    }
    return *this;
  }

  // The events of the channels and the timers.

  Rig& emitOpened(const uint32_t i_channel) {
    return *this << ports::IoEvent(ports::Opened{{0U, i_channel}});
  }

  Rig& emitText(const uint32_t i_channel, const std::string_view i_text) {
    return *this << ports::IoEvent(
               ports::Received{{0U, i_channel}, bytesOf(i_text)});
  }

  Rig& emitSent(const uint32_t i_channel) {
    return *this << ports::IoEvent(ports::Sent{{0U, i_channel}});
  }

  Rig& emitClosed(const uint32_t i_channel,
                  std::optional<base::Error> i_error = std::nullopt) {
    return *this << ports::IoEvent(ports::Closed{
               {0U, i_channel}, std::move(i_error), std::nullopt});
  }

  Rig& fire(const uint32_t i_timer) { return *this << io::TimerFired{i_timer}; }

  // The adb server accepts a stream: it answers each of its requests.
  Rig& accept(const uint32_t i_channel) {
    emitOpened(i_channel);
    emitText(i_channel, "OKAY");
    return emitText(i_channel, "OKAY");
  }

  // The steps of a start, each to the next.

  Rig& copied(const uint32_t i_base) {
    accept(i_base + Hub::CHANNEL_PUSH);
    return emitText(i_base + Hub::CHANNEL_PUSH, syncOkay());
  }
  Rig& serverRuns(const uint32_t i_base) {
    return accept(i_base + Hub::CHANNEL_SERVER);
  }
  Rig& videoOpen(const uint32_t i_base) {
    return accept(i_base + Hub::CHANNEL_VIDEO);
  }
  Rig& controlOpen(const uint32_t i_base) {
    return accept(i_base + Hub::CHANNEL_CONTROL);
  }
  Rig& connected(const uint32_t i_base) {
    copied(i_base);
    serverRuns(i_base);
    videoOpen(i_base);
    return controlOpen(i_base);
  }

  // Starts the mirror, and gives the base of its numbers: 0 if it has no run.
  uint32_t start(const uint64_t i_ticket = TICKET,
                 const uint32_t i_mirror = MIRROR) {
    *this << HubStart{i_mirror, requestOf(i_ticket), SCID, MODIFIED};
    const HubRun* const run = runOf(i_mirror);
    return run != nullptr ? run->base : 0U;
  }

  // A mirror that runs, with the news and the effects of its start cleared.
  uint32_t running(const PictureSize i_size) {
    const uint32_t first = start();
    connected(first);
    emitText(first + Hub::CHANNEL_VIDEO, begin(i_size));
    clear();
    return first;
  }

  // The tasks.

  // Runs the oldest task that waits.
  Rig& runHeld() {
    REQUIRE_FALSE(held.empty());
    const std::unique_ptr<ports::Task> task = std::move(held.front());
    held.pop_front();
    task->run();
    return settle();
  }

  // Runs the tasks that wait, and all that come later at once.
  Rig& release() {
    hold = false;
    while (!held.empty()) {
      runHeld();
    }
    return *this;
  }

  // What the hub gave.

  void clear() {
    effects.clear();
    news.clear();
    submitted.clear();
  }

  const MirrorHubState& state() const { return m_state; }

  // The run of the mirror, or null.
  const HubRun* runOf(const uint32_t i_mirror = MIRROR) const {
    const std::optional<HubRun>& run = m_state.mirrors.at(i_mirror).run;
    return run ? &*run : nullptr;
  }

  uint32_t base(const uint32_t i_mirror = MIRROR) const {
    const HubRun* const run = runOf(i_mirror);
    REQUIRE(run != nullptr);
    return run->base;
  }

  RunStage stage(const uint32_t i_mirror = MIRROR) const {
    const HubRun* const run = runOf(i_mirror);
    REQUIRE(run != nullptr);
    return run->stage;
  }

  // The channel of the last Open, of all the time.
  uint32_t lastOpen() const { return m_opened.back(); }

  size_t openedEver(const uint32_t i_channel) const {
    return static_cast<size_t>(std::ranges::count(m_opened, i_channel));
  }

  size_t openedCount() const { return m_opened.size(); }

  // How many effects of a kind with a channel the channel had, since clear.
  template <class Kind>
  size_t countOf(const uint32_t i_channel) const {
    size_t found = 0U;
    for (const io::Effect& effect : effects) {
      const auto* const one = std::get_if<Kind>(&effect);
      if (one != nullptr && one->channel == i_channel) {
        ++found;
      }
    }
    return found;
  }

  // What was written on the channel, since clear.
  std::string sentOn(const uint32_t i_channel) const {
    std::string text;
    for (const io::Effect& effect : effects) {
      const auto* const one = std::get_if<io::Send>(&effect);
      if (one != nullptr && one->channel == i_channel) {
        text += textOf(one->bytes);
      }
    }
    return text;
  }

  // The time that the last start of the timer gave, if it started.
  std::optional<std::chrono::milliseconds> timerStarted(
      const uint32_t i_timer) const {
    for (auto effect = effects.rbegin(); effect != effects.rend(); ++effect) {
      const auto* const one = std::get_if<io::StartTimer>(&*effect);
      if (one != nullptr && one->timer == i_timer) {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            one->after);
      }
    }
    return std::nullopt;
  }

  size_t timerStarts(const uint32_t i_timer) const {
    size_t found = 0U;
    for (const io::Effect& effect : effects) {
      const auto* const one = std::get_if<io::StartTimer>(&effect);
      if (one != nullptr && one->timer == i_timer) {
        ++found;
      }
    }
    return found;
  }

  bool timerCancelled(const uint32_t i_timer) const {
    for (const io::Effect& effect : effects) {
      const auto* const one = std::get_if<io::CancelTimer>(&effect);
      if (one != nullptr && one->timer == i_timer) {
        return true;
      }
    }
    return false;
  }

  // The run's four channels are closed, and its four timers cancelled.
  bool runEnded(const uint32_t i_base) const {
    bool all = true;
    for (uint32_t offset = 0U; offset < Hub::RUN_NUMBERS; ++offset) {
      if (offset <= Hub::CHANNEL_CONTROL) {
        all = all && countOf<io::Close>(i_base + offset) > 0U;
      } else {
        all = all && timerCancelled(i_base + offset);
      }
    }
    return all;
  }

  // The news of the hub of a kind, since clear.
  template <class News>
  std::vector<News> newsOf() const {
    std::vector<News> found;
    for (const MirrorHubNews& one : news) {
      if (const auto* const item = std::get_if<News>(&one)) {
        found.push_back(*item);
      }
    }
    return found;
  }

  // The events of a mirror of a kind.
  template <class Event>
  std::vector<Event> eventsOf(const uint32_t i_mirror = MIRROR) const {
    std::vector<Event> found;
    for (const HubEvent& one : newsOf<HubEvent>()) {
      if (const auto* const item = std::get_if<Event>(&one.event);
          item != nullptr && one.mirror == i_mirror) {
        found.push_back(*item);
      }
    }
    return found;
  }

  template <class Event>
  size_t eventCount(const uint32_t i_mirror = MIRROR) const {
    return eventsOf<Event>(i_mirror).size();
  }

  // The first event of a mirror of a kind, or null. It stays until the news
  // change.
  template <class Event>
  const Event* firstOf(const uint32_t i_mirror = MIRROR) const {
    for (const MirrorHubNews& one : news) {
      const auto* const item = std::get_if<HubEvent>(&one);
      if (item != nullptr && item->mirror == i_mirror) {
        if (const auto* const event = std::get_if<Event>(&item->event)) {
          return event;
        }
      }
    }
    return nullptr;
  }

  // The events of a mirror in order, by name.
  std::vector<std::string> kinds(const uint32_t i_mirror = MIRROR) const {
    std::vector<std::string> found;
    for (const HubEvent& one : newsOf<HubEvent>()) {
      if (one.mirror != i_mirror) {
        continue;
      }
      found.push_back(std::visit(
          mvu::Overloaded{
              [](const PhaseChanged& i_phase) -> std::string {
                return i_phase.step == MIRROR_STEP_PUSHING ? "pushing"
                                                           : "starting";
              },
              [](const Started&) -> std::string { return "started"; },
              [](const VideoSized&) -> std::string { return "sized"; },
              [](const Stopped&) -> std::string { return "stopped"; },
              [](const DisplaysListed&) -> std::string { return "listed"; },
              [](const ShellDone&) -> std::string { return "shell"; },
          },
          one.event));
    }
    return found;
  }

  FakeDecoder decoder;
  bool hold = false;  // the tasks wait for runHeld
  std::deque<std::unique_ptr<ports::Task>> held;
  std::vector<io::Effect> effects;  // but the tasks
  std::vector<io::ExecutorRole> submitted;
  std::vector<MirrorHubNews> news;

 private:
  void step(MirrorHubMsg i_msg) {
    auto result = Hub::apply(std::move(m_state), std::move(i_msg));
    m_state = std::move(result.state);
    for (Out& out : result.out) {
      std::visit(
          mvu::Overloaded{
              [this](io::Effect& i_effect) { perform(std::move(i_effect)); },
              [this](MirrorHubNews& i_news) {
                news.push_back(std::move(i_news));
              },
          },
          out);
    }
  }

  void perform(io::Effect i_effect) {
    if (auto* const submit = std::get_if<io::Submit>(&i_effect)) {
      submitted.push_back(submit->on);
      if (hold) {
        held.push_back(std::move(submit->task));
      } else {
        submit->task->run();
      }
      return;
    }
    if (const auto* const open = std::get_if<io::Open>(&i_effect)) {
      m_opened.push_back(open->channel);
    }
    effects.push_back(std::move(i_effect));
  }

  std::shared_ptr<Mailbox> m_mailbox;
  MirrorHubState m_state;
  std::vector<uint32_t> m_opened;
};

// A stream of a process that is open, with or without shell protocol 2.
// Gives its channel.
uint32_t openProcess(Rig& o_rig, const bool i_shellV2) {
  o_rig << HubOpenStream{
      MIRROR, STREAM, "R1", {STREAM_KIND_PROCESS, "logcat", 0U}};
  const uint32_t channel = o_rig.lastOpen();
  o_rig.emitOpened(channel);
  o_rig.emitText(channel, "OKAY");
  o_rig.emitText(channel, request(i_shellV2 ? "cmd,shell_v2" : "cmd,abb_exec"));
  o_rig.accept(channel);
  return channel;
}

// A copy of a file that is waiting to be read, with the channel.
uint32_t beginCopy(Rig& o_rig, const uint32_t i_copy,
                   std::shared_ptr<const base::ByteSource> i_data) {
  o_rig << HubPush{MIRROR,      i_copy,    "R1",    std::move(i_data),
                   TARGET_PATH, FILE_MODE, MODIFIED};
  return o_rig.lastOpen();
}

std::shared_ptr<const base::ByteSource> memory(
    const std::vector<std::byte>& i_bytes) {
  return std::make_shared<base::MemorySource>(i_bytes);
}

}  // namespace

// The start.

TEST_CASE(
    "MirrorHubUpdate: a start copies the server, starts it and connects") {
  Rig rig;
  const MirrorTimes limits = times();
  const uint32_t base = rig.start();
  const uint32_t push = base + Hub::CHANNEL_PUSH;
  const uint32_t server = base + Hub::CHANNEL_SERVER;
  const uint32_t video = base + Hub::CHANNEL_VIDEO;
  const uint32_t control = base + Hub::CHANNEL_CONTROL;

  // The copy: the app asks for the sync service, then writes the file.
  CHECK(rig.kinds() == std::vector<std::string>{"pushing"});
  CHECK(rig.countOf<io::Open>(push) == 1U);
  CHECK(rig.timerStarted(base + Hub::TIMER_LIMIT) == limits.copyLimit);
  rig.accept(push);
  const std::vector<std::byte> file(SERVER_SIZE, std::byte{1});
  CHECK(rig.sentOn(push) ==
        request("host:transport:R1") + request("sync:") +
            textOf(adb::SyncPush::encode(ServerArgs::REMOTE_PATH, 0644U, file,
                                         MODIFIED)));

  // The device takes the file: the server starts.
  rig.clear();
  rig.emitText(push, syncOkay());
  CHECK(rig.kinds() == std::vector<std::string>{"starting"});
  CHECK(rig.countOf<io::Close>(push) == 1U);
  CHECK(rig.countOf<io::Open>(server) == 1U);
  CHECK(rig.timerStarted(base + Hub::TIMER_LIMIT) == limits.connectLimit);
  rig.accept(server);
  const std::string command = ServerArgs::mirror(SCID, 0U, 0U);
  CHECK(command.find(" scid=") != std::string::npos);
  CHECK(command.find(" display_id=0 ") != std::string::npos);
  CHECK(rig.sentOn(server) ==
        request("host:transport:R1") + request("shell:" + command));

  // The video connects to the server's socket, then the control.
  CHECK(rig.countOf<io::Open>(video) == 1U);
  CHECK(rig.countOf<io::Open>(control) == 0U);
  rig.accept(video);
  const std::string socket =
      request("localabstract:" + ServerArgs::socketName(SCID));
  CHECK(rig.sentOn(video) == request("host:transport:R1") + socket);
  CHECK(rig.countOf<io::Open>(control) == 1U);
  CHECK(rig.countOf<io::PauseRead>(video) == 1U);
  rig.accept(control);
  CHECK(rig.sentOn(control) == request("host:transport:R1") + socket);
  CHECK(rig.countOf<io::ResumeRead>(video) == 1U);
  CHECK(rig.timerCancelled(base + Hub::TIMER_LIMIT));
  CHECK(rig.eventCount<Started>() == 0U);

  rig.emitText(video, begin(PORTRAIT));
  const auto* const started = rig.firstOf<Started>();
  REQUIRE(started != nullptr);
  CHECK(started->ticket == TICKET);
  CHECK(started->deviceName == "SM-X133");
  CHECK(started->width == 800U);
  CHECK(started->height == 1340U);
}

TEST_CASE(
    "MirrorHubUpdate: the copy has the server file, as the device wants") {
  Rig rig;
  const uint32_t base = rig.start();
  rig.accept(base + Hub::CHANNEL_PUSH);
  const std::string sent = rig.sentOn(base + Hub::CHANNEL_PUSH);
  // After the two requests: SEND with the path and the mode, DATA, DONE.
  const std::string copy = sent.substr(request("host:transport:R1").size() +
                                       request("sync:").size());
  CHECK(copy.starts_with("SEND"));
  CHECK(copy.find(std::string(ServerArgs::REMOTE_PATH) + ",420") !=
        std::string::npos);
  CHECK(copy.find("DATA") != std::string::npos);
  CHECK(copy.find("DONE") != std::string::npos);
}

TEST_CASE("MirrorHubUpdate: Started waits for the control channel") {
  Rig rig;
  const uint32_t base = rig.start();
  rig.copied(base);
  rig.serverRuns(base);
  rig.videoOpen(base);
  // The video has its first bytes, but the control channel is not open.
  rig.emitText(base + Hub::CHANNEL_VIDEO, begin(PORTRAIT));
  CHECK(rig.eventCount<Started>() == 0U);
  CHECK(rig.stage() == RUN_STAGE_CONTROL);

  rig.controlOpen(base);
  const auto* const started = rig.firstOf<Started>();
  REQUIRE(started != nullptr);
  CHECK(started->width == 800U);
  CHECK(rig.stage() == RUN_STAGE_RUNNING);
}

TEST_CASE("MirrorHubUpdate: video bytes that come with the answer are kept") {
  Rig rig;
  const uint32_t base = rig.start();
  rig.copied(base);
  rig.serverRuns(base);
  const uint32_t video = base + Hub::CHANNEL_VIDEO;
  rig.emitOpened(video);
  rig.emitText(video, "OKAY");
  rig.emitText(video, "OKAY" + begin(PORTRAIT));
  CHECK(rig.eventCount<Started>() == 0U);
  rig.controlOpen(base);
  CHECK(rig.eventCount<Started>() == 1U);
}

// The video.

TEST_CASE("MirrorHubUpdate: the first packet is the config and the key frame") {
  Rig rig;
  const uint32_t base = rig.running(WIDE);
  rig.emitText(base + Hub::CHANNEL_VIDEO, packet(CONFIG, 0U, config()) +
                                              packet(KEY, 1000U, "KEY") +
                                              packet(0U, 2000U, "FRAME"));

  REQUIRE(rig.decoder.packets.size() == 2U);
  const ports::VideoPacket& first = rig.decoder.packets[0];
  CHECK(textOf(first.bytes) == config() + "KEY");
  CHECK(first.isKeyFrame);
  CHECK(first.pts == 1000U);
  CHECK(first.codec == "avc1.640028");
  CHECK(first.width == 1920U);
  CHECK(first.height == 1080U);
  const ports::VideoPacket& second = rig.decoder.packets[1];
  CHECK(textOf(second.bytes) == "FRAME");
  CHECK_FALSE(second.isKeyFrame);
  // The size is the first session packet's: no news of a new size, though the
  // SPS says the same.
  CHECK(rig.eventCount<VideoSized>() == 0U);
}

TEST_CASE("MirrorHubUpdate: packets cut in pieces arrive whole") {
  Rig rig;
  const uint32_t base = rig.running(WIDE);
  const std::string bytes =
      packet(CONFIG, 0U, config()) + packet(KEY, 1000U, "KEY");
  for (size_t at = 0U; at < bytes.size(); at += 7U) {
    rig.emitText(base + Hub::CHANNEL_VIDEO, bytes.substr(at, 7U));
  }
  REQUIRE(rig.decoder.packets.size() == 1U);
  CHECK(textOf(rig.decoder.packets[0].bytes) == config() + "KEY");
}

TEST_CASE("MirrorHubUpdate: a session packet of a new size tells the size") {
  Rig rig;
  const uint32_t base = rig.running(PORTRAIT);
  // A rotation: the session packet, then the config and the key frame.
  rig.emitText(base + Hub::CHANNEL_VIDEO, session(TURNED) +
                                              packet(CONFIG, 0U, config()) +
                                              packet(KEY, 1000U, "KEY"));

  const auto* const sized = rig.firstOf<VideoSized>();
  REQUIRE(sized != nullptr);
  CHECK(sized->ticket == TICKET);
  CHECK(sized->width == 1340U);
  CHECK(sized->height == 800U);
  REQUIRE(rig.decoder.packets.size() == 1U);
  CHECK(rig.decoder.packets[0].width == 1340U);
  CHECK(rig.decoder.packets[0].height == 800U);
}

TEST_CASE("MirrorHubUpdate: a session packet of the same size tells nothing") {
  Rig rig;
  const uint32_t base = rig.running(PORTRAIT);
  rig.emitText(base + Hub::CHANNEL_VIDEO,
               session(PORTRAIT) + packet(KEY, 1000U, "KEY"));
  CHECK(rig.eventCount<VideoSized>() == 0U);
  CHECK(rig.decoder.packets.size() == 1U);
}

TEST_CASE("MirrorHubUpdate: a packet before the first session is an error") {
  Rig rig;
  const uint32_t base = rig.start();
  rig.connected(base);
  rig.emitText(base + Hub::CHANNEL_VIDEO, intro() + packet(KEY, 1U, "KEY"));

  const auto* const stopped = rig.firstOf<Stopped>();
  REQUIRE(stopped != nullptr);
  CHECK(messageOf(stopped) == "unexpected packet (not a session header)");
  CHECK(rig.eventCount<Started>() == 0U);
}

TEST_CASE("MirrorHubUpdate: a video that is not H.264 is an error") {
  Rig rig;
  const uint32_t base = rig.start();
  rig.connected(base);
  std::string other = intro();
  other.back() = 'x';
  rig.emitText(base + Hub::CHANNEL_VIDEO, other + session(SMALL));
  CHECK(messageOf(rig.firstOf<Stopped>()) ==
        "the device does not send H.264 video");
}

// The server does not start.

TEST_CASE("MirrorHubUpdate: a connect that is refused is tried again") {
  Rig rig;
  const uint32_t base = rig.start();
  const uint32_t video = base + Hub::CHANNEL_VIDEO;
  rig.copied(base);
  rig.serverRuns(base);
  rig.emitOpened(video);
  rig.emitText(video, "OKAY");
  rig.clear();
  rig.emitText(video, refusal("connection refused"));
  CHECK(rig.countOf<io::Close>(video) == 1U);
  CHECK(rig.timerStarted(base + Hub::TIMER_RETRY) == times().retryPause);
  CHECK(rig.eventCount<Stopped>() == 0U);

  rig.clear();
  rig.fire(base + Hub::TIMER_RETRY);
  CHECK(rig.countOf<io::Open>(video) == 1U);
  rig.accept(video);
  rig.controlOpen(base);
  rig.emitText(video, begin(PORTRAIT));
  CHECK(rig.eventCount<Started>() == 1U);
}

TEST_CASE("MirrorHubUpdate: a control channel that is refused is tried again") {
  Rig rig;
  const uint32_t base = rig.start();
  const uint32_t control = base + Hub::CHANNEL_CONTROL;
  rig.copied(base);
  rig.serverRuns(base);
  rig.videoOpen(base);
  rig.emitOpened(control);
  rig.emitText(control, "OKAY");
  rig.emitText(control, refusal("connection refused"));
  rig.clear();
  rig.fire(base + Hub::TIMER_RETRY);
  CHECK(rig.countOf<io::Open>(control) == 1U);
  CHECK(rig.countOf<io::Open>(base + Hub::CHANNEL_VIDEO) == 0U);
}

TEST_CASE("MirrorHubUpdate: a server that does not start in time is an error") {
  Rig rig;
  const uint32_t base = rig.start();
  rig.copied(base);
  rig.serverRuns(base);
  const uint32_t video = base + Hub::CHANNEL_VIDEO;
  rig.emitOpened(video);
  rig.emitText(video, "OKAY");
  rig.emitText(video, refusal("connection refused"));
  rig.fire(base + Hub::TIMER_LIMIT);

  const auto* const stopped = rig.firstOf<Stopped>();
  REQUIRE(stopped != nullptr);
  CHECK(messageOf(stopped).starts_with("the server did not start in time"));
  CHECK(messageOf(stopped) ==
        "the server did not start in time: connection refused");
  CHECK(rig.runEnded(base));
}

TEST_CASE("MirrorHubUpdate: a server that gives no answer is too slow") {
  Rig rig;
  const uint32_t base = rig.start();
  rig.copied(base);
  rig.serverRuns(base);
  rig.fire(base + Hub::TIMER_LIMIT);
  CHECK(messageOf(rig.firstOf<Stopped>()) ==
        "the server did not start in time: no answer");
}

TEST_CASE("MirrorHubUpdate: a control channel that never opens is too slow") {
  Rig rig;
  const uint32_t base = rig.start();
  rig.copied(base);
  rig.serverRuns(base);
  rig.videoOpen(base);
  CHECK(rig.stage() == RUN_STAGE_CONTROL);
  rig.fire(base + Hub::TIMER_LIMIT);

  CHECK(messageOf(rig.firstOf<Stopped>()) ==
        "the server did not start in time: no answer");
  CHECK(rig.runEnded(base));
}

TEST_CASE("MirrorHubUpdate: a server that says why it ends gives its error") {
  Rig rig;
  const uint32_t base = rig.start(4U);
  rig.copied(base);
  rig.serverRuns(base);
  const uint32_t server = base + Hub::CHANNEL_SERVER;
  rig.emitText(server,
               "[server] INFO: scrcpy 4.1\n[server] ERROR: Could not open "
               "video stream\n");
  rig.emitClosed(server);

  const auto* const stopped = rig.firstOf<Stopped>();
  REQUIRE(stopped != nullptr);
  CHECK(stopped->ticket == 4U);
  CHECK(messageOf(stopped) == "Could not open video stream");
  CHECK(rig.eventCount<Started>() == 0U);
  CHECK(rig.runEnded(base));
}

TEST_CASE(
    "MirrorHubUpdate: a server that ends while connecting fails at once") {
  Rig rig;
  const uint32_t base = rig.start();
  rig.copied(base);
  rig.serverRuns(base);
  rig.emitClosed(base + Hub::CHANNEL_SERVER);
  CHECK(messageOf(rig.firstOf<Stopped>()) ==
        "the server ended before it could start");
}

TEST_CASE(
    "MirrorHubUpdate: a server that ends while a connect is refused gives its "
    "error") {
  Rig rig;
  const uint32_t base = rig.start();
  rig.copied(base);
  rig.serverRuns(base);
  const uint32_t video = base + Hub::CHANNEL_VIDEO;
  rig.emitOpened(video);
  rig.emitText(video, "OKAY");
  rig.emitText(base + Hub::CHANNEL_SERVER, "[server] ERROR: no display\n");
  rig.emitText(video, refusal("connection refused"));
  CHECK(rig.eventCount<Stopped>() == 0U);
  rig.emitClosed(base + Hub::CHANNEL_SERVER);
  CHECK(messageOf(rig.firstOf<Stopped>()) == "no display");
}

TEST_CASE("MirrorHubUpdate: a shell that is refused ends the mirror") {
  Rig rig;
  const uint32_t base = rig.start();
  rig.copied(base);
  const uint32_t server = base + Hub::CHANNEL_SERVER;
  rig.emitOpened(server);
  rig.emitText(server, "OKAY");
  rig.emitText(server, refusal("device offline"));
  CHECK(messageOf(rig.firstOf<Stopped>()) == "device offline");
}

// The copy does not work.

TEST_CASE("MirrorHubUpdate: a refused copy ends the mirror with the reason") {
  Rig rig;
  const uint32_t base = rig.start();
  rig.accept(base + Hub::CHANNEL_PUSH);
  rig.emitText(base + Hub::CHANNEL_PUSH, syncFail("no room"));

  const auto* const stopped = rig.firstOf<Stopped>();
  REQUIRE(stopped != nullptr);
  CHECK(messageOf(stopped) == "the device refused the file: no room");
  // No server shell opens.
  CHECK(rig.openedEver(base + Hub::CHANNEL_SERVER) == 0U);
  CHECK(rig.runEnded(base));
}

TEST_CASE("MirrorHubUpdate: a copy that is cut ends the mirror") {
  Rig rig;
  const uint32_t base = rig.start();
  rig.accept(base + Hub::CHANNEL_PUSH);
  rig.emitClosed(base + Hub::CHANNEL_PUSH);
  CHECK(messageOf(rig.firstOf<Stopped>()) ==
        "the connection ended before the copy did");
}

TEST_CASE("MirrorHubUpdate: a copy that gets no answer in time ends") {
  Rig rig;
  const uint32_t base = rig.start();
  rig.accept(base + Hub::CHANNEL_PUSH);
  rig.fire(base + Hub::TIMER_LIMIT);
  CHECK(messageOf(rig.firstOf<Stopped>()) ==
        "the device did not answer to the copy");
}

TEST_CASE(
    "MirrorHubUpdate: an adb server that refuses the copy gives its reason") {
  Rig rig;
  const uint32_t base = rig.start();
  const uint32_t push = base + Hub::CHANNEL_PUSH;
  rig.emitOpened(push);
  rig.emitText(push, refusal("device not found"));
  CHECK(messageOf(rig.firstOf<Stopped>()) == "device not found");
}

TEST_CASE("MirrorHubUpdate: a start without a decoder says it is missing") {
  Rig rig;
  rig << HubJoin{OTHER, nullptr};
  rig.start(9U, OTHER);

  const auto* const stopped = rig.firstOf<Stopped>(OTHER);
  REQUIRE(stopped != nullptr);
  CHECK(stopped->ticket == 9U);
  CHECK(messageOf(stopped) == "the video decoder is missing");
  CHECK(rig.openedCount() == 0U);
  CHECK(rig.effects.empty());
}

// The video ends.

TEST_CASE("MirrorHubUpdate: a video that ends waits for the last words") {
  Rig rig;
  const uint32_t base = rig.running(PORTRAIT);
  rig.emitClosed(base + Hub::CHANNEL_VIDEO);

  CHECK(rig.eventCount<Stopped>() == 0U);
  CHECK(rig.stage() == RUN_STAGE_LAST_WORDS);
  CHECK(rig.timerStarted(base + Hub::TIMER_GRACE) == times().logGrace);
  CHECK(rig.countOf<io::Close>(base + Hub::CHANNEL_CONTROL) == 1U);

  rig.fire(base + Hub::TIMER_GRACE);
  const auto* const stopped = rig.firstOf<Stopped>();
  REQUIRE(stopped != nullptr);
  CHECK(messageOf(stopped) == "the connection to the device ended");
  CHECK(rig.decoder.resets == 1U);
  // Everything is let go, so that the server ends.
  CHECK(rig.runEnded(base));
}

TEST_CASE("MirrorHubUpdate: a video that ends and a server that ends stop it") {
  Rig rig;
  const uint32_t base = rig.running(PORTRAIT);
  rig.emitClosed(base + Hub::CHANNEL_VIDEO);
  rig.emitClosed(base + Hub::CHANNEL_SERVER);

  CHECK(messageOf(rig.firstOf<Stopped>()) ==
        "the connection to the device ended");
  CHECK(rig.eventCount<Stopped>() == 1U);
  CHECK(rig.decoder.resets == 1U);
}

TEST_CASE("MirrorHubUpdate: the error that the server wrote wins") {
  Rig rig;
  const uint32_t base = rig.running(PORTRAIT);
  rig.emitText(base + Hub::CHANNEL_SERVER, "[server] ERROR: Display is gone\n");
  rig.emitClosed(base + Hub::CHANNEL_VIDEO);
  rig.emitClosed(base + Hub::CHANNEL_SERVER);
  CHECK(messageOf(rig.firstOf<Stopped>()) == "Display is gone");
}

TEST_CASE(
    "MirrorHubUpdate: a server that ended first has said its last words") {
  Rig rig;
  const uint32_t base = rig.running(PORTRAIT);
  rig.emitText(base + Hub::CHANNEL_SERVER, "[server] ERROR: Display is gone\n");
  rig.emitClosed(base + Hub::CHANNEL_SERVER);
  CHECK(rig.eventCount<Stopped>() == 0U);  // the video tells the end

  rig.emitClosed(base + Hub::CHANNEL_VIDEO);
  CHECK(messageOf(rig.firstOf<Stopped>()) == "Display is gone");
  CHECK(rig.decoder.resets == 1U);
}

TEST_CASE("MirrorHubUpdate: a control channel that ends ends the mirror too") {
  Rig rig;
  const uint32_t base = rig.running(PORTRAIT);
  rig.emitClosed(base + Hub::CHANNEL_CONTROL);
  CHECK(rig.stage() == RUN_STAGE_LAST_WORDS);
  rig.fire(base + Hub::TIMER_GRACE);
  CHECK(messageOf(rig.firstOf<Stopped>()) ==
        "the connection to the device ended");
}

TEST_CASE("MirrorHubUpdate: a video that breaks ends with the error") {
  Rig rig;
  const uint32_t base = rig.running(PORTRAIT);
  rig.emitClosed(base + Hub::CHANNEL_VIDEO,
                 base::Error{base::ERROR_CODE_IO, "broken pipe"});
  CHECK(messageOf(rig.firstOf<Stopped>()) == "broken pipe");
}

TEST_CASE("MirrorHubUpdate: a video that never comes says so") {
  Rig rig;
  const uint32_t base = rig.start();
  rig.connected(base);
  rig.emitClosed(base + Hub::CHANNEL_VIDEO);
  rig.fire(base + Hub::TIMER_GRACE);
  CHECK(messageOf(rig.firstOf<Stopped>()) == "the device sent no video");
}

TEST_CASE("MirrorHubUpdate: a decoder that fails ends the mirror") {
  Rig rig;
  const uint32_t base = rig.running(WIDE);
  rig.decoder.failure = base::Error{base::ERROR_CODE_IO, "the decoder failed"};
  rig.emitText(base + Hub::CHANNEL_VIDEO,
               packet(CONFIG, 0U, config()) + packet(KEY, 1U, "KEY"));

  CHECK(messageOf(rig.firstOf<Stopped>()) == "the decoder failed");
  CHECK(rig.runEnded(base));
  CHECK(rig.decoder.resets == 1U);
}

// A stop.

TEST_CASE("MirrorHubUpdate: a stop during the copy ends it without an error") {
  Rig rig;
  const uint32_t base = rig.start();
  rig.accept(base + Hub::CHANNEL_PUSH);
  rig.clear();
  rig << HubStop{MIRROR};

  const auto* const stopped = rig.firstOf<Stopped>();
  REQUIRE(stopped != nullptr);
  CHECK_FALSE(stopped->error.has_value());
  CHECK(rig.runEnded(base));
  CHECK(rig.decoder.resets == 1U);
  // No server starts, and later events of the copy are ignored.
  CHECK(rig.openedEver(base + Hub::CHANNEL_SERVER) == 0U);
  rig.clear();
  rig.emitClosed(base + Hub::CHANNEL_PUSH,
                 base::Error{base::ERROR_CODE_IO, "late"});
  CHECK(rig.news.empty());
  CHECK(rig.effects.empty());
}

TEST_CASE("MirrorHubUpdate: a stop while the server starts ends it") {
  Rig rig;
  const uint32_t base = rig.start();
  rig.copied(base);
  rig.serverRuns(base);
  rig.emitOpened(base + Hub::CHANNEL_VIDEO);
  rig.clear();
  rig << HubStop{MIRROR};

  const auto* const stopped = rig.firstOf<Stopped>();
  REQUIRE(stopped != nullptr);
  CHECK_FALSE(stopped->error.has_value());
  CHECK(rig.runEnded(base));
}

TEST_CASE("MirrorHubUpdate: a stop of a running mirror cancels everything") {
  Rig rig;
  const uint32_t base = rig.running(PORTRAIT);
  rig << HubStop{MIRROR};

  const auto* const stopped = rig.firstOf<Stopped>();
  REQUIRE(stopped != nullptr);
  CHECK_FALSE(stopped->error.has_value());
  CHECK(rig.runEnded(base));
  CHECK(rig.decoder.resets == 1U);
  CHECK_FALSE(rig.state().mirrors.at(MIRROR).run.has_value());
}

TEST_CASE("MirrorHubUpdate: a stop with no mirror running does nothing") {
  Rig rig;
  rig << HubStop{MIRROR};
  CHECK(rig.news.empty());
  CHECK(rig.effects.empty());
}

TEST_CASE("MirrorHubUpdate: a stop while the last words wait has no error") {
  Rig rig;
  const uint32_t base = rig.running(PORTRAIT);
  rig.emitClosed(base + Hub::CHANNEL_VIDEO);
  rig << HubStop{MIRROR};

  const auto* const stopped = rig.firstOf<Stopped>();
  REQUIRE(stopped != nullptr);
  CHECK_FALSE(stopped->error.has_value());
}

// The control messages.

TEST_CASE("MirrorHubUpdate: control messages go to the control channel") {
  Rig rig;
  const uint32_t base = rig.running(PORTRAIT);
  const Touch down{TOUCH_ACTION_DOWN, 10U, 20U, 800U, 1340U};
  const Touch up{TOUCH_ACTION_UP, 11U, 21U, 800U, 1340U};
  rig << HubControl{MIRROR, down} << HubControl{MIRROR, up};

  const uint32_t control = base + Hub::CHANNEL_CONTROL;
  CHECK(rig.sentOn(control) ==
        textOf(ControlCodec::encode(down)) + textOf(ControlCodec::encode(up)));
  // Nothing goes to the video channel.
  CHECK(rig.sentOn(base + Hub::CHANNEL_VIDEO).empty());
  // One timer for the writes that wait.
  CHECK(rig.timerStarts(base + Hub::TIMER_WRITE) == 1U);
  CHECK(rig.timerStarted(base + Hub::TIMER_WRITE) == times().controlWrite);
  rig.clear();
  rig.emitSent(control);
  CHECK(rig.timerCancelled(base + Hub::TIMER_WRITE));
  // The next message starts the timer again.
  rig << HubControl{MIRROR, up};
  CHECK(rig.timerStarts(base + Hub::TIMER_WRITE) == 1U);
}

TEST_CASE("MirrorHubUpdate: a message with no mirror running is dropped") {
  Rig rig;
  rig << HubControl{MIRROR, Touch{TOUCH_ACTION_UP, 1U, 1U, 10U, 10U}};
  CHECK(rig.news.empty());
  CHECK(rig.effects.empty());
}

TEST_CASE("MirrorHubUpdate: a message before the mirror runs is dropped") {
  Rig rig;
  rig.start();
  rig.clear();
  rig << HubControl{MIRROR, Touch{TOUCH_ACTION_UP, 1U, 1U, 10U, 10U}};
  CHECK(rig.effects.empty());
}

TEST_CASE("MirrorHubUpdate: a message sent before a stop is written first") {
  Rig rig;
  const uint32_t base = rig.running(PORTRAIT);
  const Touch up{TOUCH_ACTION_UP, 11U, 21U, 800U, 1340U};
  rig << HubControl{MIRROR, up} << HubStop{MIRROR};

  // The stop waits for the bytes to be written.
  CHECK(rig.eventCount<Stopped>() == 0U);
  CHECK(rig.stage() == RUN_STAGE_FLUSHING);
  CHECK(rig.sentOn(base + Hub::CHANNEL_CONTROL) ==
        textOf(ControlCodec::encode(up)));

  rig.emitSent(base + Hub::CHANNEL_CONTROL);
  const auto* const stopped = rig.firstOf<Stopped>();
  REQUIRE(stopped != nullptr);
  CHECK_FALSE(stopped->error.has_value());
  CHECK(rig.runEnded(base));
  CHECK(rig.decoder.resets == 1U);
}

TEST_CASE("MirrorHubUpdate: a write that takes too long ends the stop") {
  Rig rig;
  const uint32_t base = rig.running(PORTRAIT);
  rig << HubControl{MIRROR, Touch{TOUCH_ACTION_UP, 1U, 1U, 10U, 10U}}
      << HubStop{MIRROR};
  rig.fire(base + Hub::TIMER_WRITE);

  const auto* const stopped = rig.firstOf<Stopped>();
  REQUIRE(stopped != nullptr);
  CHECK_FALSE(stopped->error.has_value());
  CHECK(rig.runEnded(base));
}

TEST_CASE("MirrorHubUpdate: a write that takes too long ends the run") {
  Rig rig;
  const uint32_t base = rig.running(PORTRAIT);
  rig << HubControl{MIRROR, Touch{TOUCH_ACTION_UP, 1U, 1U, 10U, 10U}};
  rig.fire(base + Hub::TIMER_WRITE);
  CHECK(rig.eventCount<Stopped>() == 1U);
  const auto* const stopped = rig.firstOf<Stopped>();
  REQUIRE(stopped != nullptr);
  REQUIRE(stopped->error.has_value());
  CHECK(stopped->error->message == "the device did not take the input in time");
  CHECK(rig.runEnded(base));
}

TEST_CASE("MirrorHubUpdate: the queue of control messages has a limit") {
  Rig rig;
  const uint32_t base = rig.running(PORTRAIT);
  const Touch up{TOUCH_ACTION_UP, 1U, 1U, 10U, 10U};
  for (uint32_t index = 0U; index < Hub::LARGEST_QUEUE + 10U; ++index) {
    rig << HubControl{MIRROR, up};
  }
  const size_t one = ControlCodec::encode(up).size();
  CHECK(rig.sentOn(base + Hub::CHANNEL_CONTROL).size() ==
        one * Hub::LARGEST_QUEUE);
}

// Two starts, two mirrors.

TEST_CASE("MirrorHubUpdate: a new start ends the run before it") {
  Rig rig;
  const uint32_t first = rig.running(PORTRAIT);
  const uint32_t second = rig.start(2U);

  // The first run is over before the second one begins.
  CHECK(rig.kinds() == std::vector<std::string>{"stopped", "pushing"});
  const auto* const stopped = rig.firstOf<Stopped>();
  REQUIRE(stopped != nullptr);
  CHECK(stopped->ticket == TICKET);
  CHECK_FALSE(stopped->error.has_value());
  CHECK(rig.eventsOf<PhaseChanged>().front().ticket == 2U);
  CHECK(rig.runEnded(first));
  CHECK(second != first);
  // The server is copied twice.
  CHECK(rig.openedEver(first + Hub::CHANNEL_PUSH) == 1U);
  CHECK(rig.openedEver(second + Hub::CHANNEL_PUSH) == 1U);

  rig.connected(second);
  rig.emitText(second + Hub::CHANNEL_VIDEO, begin(WIDE));
  const auto* const started = rig.firstOf<Started>();
  REQUIRE(started != nullptr);
  CHECK(started->ticket == 2U);
  CHECK(started->width == 1920U);
}

TEST_CASE("MirrorHubUpdate: events of the run before are ignored") {
  Rig rig;
  const uint32_t first = rig.running(PORTRAIT);
  const uint32_t second = rig.start(2U);
  rig.clear();
  rig.emitClosed(first + Hub::CHANNEL_VIDEO);
  rig.fire(first + Hub::TIMER_GRACE);
  CHECK(rig.news.empty());
  CHECK(rig.effects.empty());
  CHECK(rig.stage() == RUN_STAGE_PUSHING);
  CHECK(rig.base() == second);
}

TEST_CASE("MirrorHubUpdate: the second mirror copies once the first is up") {
  Rig rig;
  FakeDecoder other;
  rig << HubJoin{OTHER, &other};
  const uint32_t first = rig.start(1U, MIRROR);
  const uint32_t second = rig.start(2U, OTHER);

  CHECK(rig.kinds(MIRROR) == std::vector<std::string>{"pushing"});
  CHECK(rig.kinds(OTHER).empty());
  CHECK(rig.openedEver(second + Hub::CHANNEL_PUSH) == 0U);
  CHECK(rig.stage(OTHER) == RUN_STAGE_QUEUED);

  rig.copied(first);
  rig.serverRuns(first);
  const uint32_t video = first + Hub::CHANNEL_VIDEO;
  rig.emitOpened(video);
  rig.emitText(video, "OKAY");
  CHECK(rig.kinds(OTHER).empty());

  // The server has read its file: the next mirror may copy its own.
  rig.emitText(video, "OKAY");
  CHECK(rig.kinds(OTHER) == std::vector<std::string>{"pushing"});
  CHECK(rig.openedEver(second + Hub::CHANNEL_PUSH) == 1U);
  CHECK(rig.stage(OTHER) == RUN_STAGE_PUSHING);
}

TEST_CASE("MirrorHubUpdate: the second mirror copies when the first fails") {
  Rig rig;
  FakeDecoder other;
  rig << HubJoin{OTHER, &other};
  const uint32_t first = rig.start(1U, MIRROR);
  const uint32_t second = rig.start(2U, OTHER);
  rig.accept(first + Hub::CHANNEL_PUSH);
  rig.emitText(first + Hub::CHANNEL_PUSH, syncFail("no room"));

  CHECK(rig.kinds(MIRROR) == std::vector<std::string>{"pushing", "stopped"});
  CHECK(rig.kinds(OTHER) == std::vector<std::string>{"pushing"});
  CHECK(rig.openedEver(second + Hub::CHANNEL_PUSH) == 1U);
}

TEST_CASE(
    "MirrorHubUpdate: a queued mirror that starts again waits behind the "
    "first") {
  Rig rig;
  FakeDecoder other;
  rig << HubJoin{OTHER, &other};
  rig.start(1U, MIRROR);
  const uint32_t second = rig.start(2U, OTHER);
  rig.start(3U, OTHER);  // the second run replaces the first, which waits
  rig << HubStop{MIRROR};

  CHECK(rig.eventCount<Stopped>(MIRROR) == 1U);
  CHECK(rig.eventCount<Stopped>(OTHER) == 1U);
  CHECK(rig.kinds(OTHER).back() == "pushing");
  CHECK(rig.base(OTHER) != second);
  CHECK(rig.openedEver(rig.base(OTHER) + Hub::CHANNEL_PUSH) == 1U);
}

// A decoder that is behind.

TEST_CASE("MirrorHubUpdate: packets before the last key frame go when behind") {
  Rig rig;
  const uint32_t base = rig.running(WIDE);
  const uint32_t video = base + Hub::CHANNEL_VIDEO;
  rig.hold = true;
  // The decoder is out with the first key frame.
  rig.emitText(video, packet(CONFIG, 0U, config()) + packet(KEY, 1U, "K0"));
  REQUIRE(rig.held.size() == 1U);
  CHECK(rig.submitted == std::vector<io::ExecutorRole>{io::EXECUTOR_ROLE_CPU});

  // 20 frames, a key frame, 15 frames: more than MOST_WAITING_PACKETS.
  std::string bytes;
  for (uint64_t pts = 2U; pts <= 21U; ++pts) {
    bytes += packet(0U, pts, "F");
  }
  bytes += packet(KEY, 22U, "K1");
  for (uint64_t pts = 23U; pts <= 37U; ++pts) {
    bytes += packet(0U, pts, "F");
  }
  rig.emitText(video, bytes);
  CHECK(rig.sentOn(base + Hub::CHANNEL_CONTROL).empty());

  rig.release();
  // The first packet, then the key frame and the 15 frames after it.
  REQUIRE(rig.decoder.packets.size() == 17U);
  CHECK(rig.decoder.packets[0].pts == 1U);
  CHECK(rig.decoder.packets[1].pts == 22U);
  CHECK(rig.decoder.packets[1].isKeyFrame);
  CHECK(rig.decoder.packets.back().pts == 37U);
  CHECK(rig.eventCount<Stopped>() == 0U);
}

TEST_CASE(
    "MirrorHubUpdate: with no key frame all go, and a new video is asked") {
  Rig rig;
  const uint32_t base = rig.running(WIDE);
  const uint32_t video = base + Hub::CHANNEL_VIDEO;
  rig.hold = true;
  rig.emitText(video, packet(CONFIG, 0U, config()) + packet(KEY, 1U, "K0"));
  REQUIRE(rig.held.size() == 1U);

  std::string frames;
  for (uint64_t pts = 2U; pts < 2U + Hub::MOST_WAITING_PACKETS + 1U; ++pts) {
    frames += packet(0U, pts, "F");
  }
  rig.emitText(video, frames);
  // The server is asked to start the video again from a key frame.
  CHECK(rig.sentOn(base + Hub::CHANNEL_CONTROL) ==
        std::string(1U, static_cast<char>(RESET_VIDEO)));

  // The frames that come before a key frame are skipped.
  rig.emitText(video, packet(0U, 100U, "F"));
  rig.emitText(video, packet(KEY, 101U, "K1") + packet(0U, 102U, "F"));
  rig.release();

  REQUIRE(rig.decoder.packets.size() == 3U);
  CHECK(rig.decoder.packets[0].pts == 1U);
  CHECK(rig.decoder.packets[1].pts == 101U);
  CHECK(rig.decoder.packets[1].isKeyFrame);
  CHECK(rig.decoder.packets[2].pts == 102U);
}

TEST_CASE("MirrorHubUpdate: few packets that wait are kept") {
  Rig rig;
  const uint32_t base = rig.running(WIDE);
  const uint32_t video = base + Hub::CHANNEL_VIDEO;
  rig.hold = true;
  rig.emitText(video, packet(CONFIG, 0U, config()) + packet(KEY, 1U, "K0"));
  std::string frames;
  for (uint64_t pts = 2U; pts < 2U + Hub::MOST_WAITING_PACKETS; ++pts) {
    frames += packet(0U, pts, "F");
  }
  rig.emitText(video, frames);
  CHECK(rig.sentOn(base + Hub::CHANNEL_CONTROL).empty());
  rig.release();
  CHECK(rig.decoder.packets.size() == 1U + Hub::MOST_WAITING_PACKETS);
}

TEST_CASE("MirrorHubUpdate: a stop while the decoder is out resets it after") {
  Rig rig;
  const uint32_t base = rig.running(WIDE);
  rig.hold = true;
  rig.emitText(base + Hub::CHANNEL_VIDEO,
               packet(CONFIG, 0U, config()) + packet(KEY, 1U, "K0"));
  rig << HubStop{MIRROR};
  CHECK(rig.eventCount<Stopped>() == 1U);
  CHECK(rig.decoder.resets == 0U);  // the task has the decoder

  rig.release();
  CHECK(rig.decoder.packets.size() == 1U);
  CHECK(rig.decoder.resets == 1U);
}

// The list of displays.

TEST_CASE("MirrorHubUpdate: the displays are listed with the shell command") {
  Rig rig;
  rig << HubListDisplays{MIRROR, "R1", 7U};
  const uint32_t channel = rig.lastOpen();
  CHECK(rig.timerStarted(channel + 1U) == times().listLimit);
  rig.accept(channel);
  CHECK(rig.sentOn(channel) ==
        request("host:transport:R1") + request("shell:dumpsys display"));
  rig.emitText(channel,
               "  Display 0:\n"
               "    mDisplayId=0\n"
               "    mPrimaryDisplayDevice=Built-in Screen\n"
               "    mBaseDisplayInfo=DisplayInfo{\"Built-in Screen\", real "
               "1920 x 1200}\n");
  CHECK(rig.eventCount<DisplaysListed>() == 0U);
  rig.clear();
  rig.emitClosed(channel);

  const auto* const listed = rig.firstOf<DisplaysListed>();
  REQUIRE(listed != nullptr);
  CHECK(listed->ticket == 7U);
  CHECK_FALSE(listed->error.has_value());
  CHECK(listed->displays ==
        std::vector<Display>{{0U, 1920U, 1200U, "Built-in Screen"}});
  CHECK(rig.timerCancelled(channel + 1U));
  // The server is not needed: nothing is copied.
  CHECK_FALSE(rig.state().mirrors.at(MIRROR).run.has_value());
  CHECK_FALSE(rig.state().mirrors.at(MIRROR).listing.has_value());
}

TEST_CASE("MirrorHubUpdate: a listing with no display is an error") {
  Rig rig;
  rig << HubListDisplays{MIRROR, "R1", 3U};
  const uint32_t channel = rig.lastOpen();
  rig.accept(channel);
  rig.emitText(channel, "nothing useful\n");
  rig.emitClosed(channel);

  const auto* const listed = rig.firstOf<DisplaysListed>();
  REQUIRE(listed != nullptr);
  CHECK(listed->ticket == 3U);
  CHECK(messageOf(listed) == "the device lists no displays");
}

TEST_CASE("MirrorHubUpdate: a listing that is refused gives the reason") {
  Rig rig;
  rig << HubListDisplays{MIRROR, "R1", 3U};
  const uint32_t channel = rig.lastOpen();
  rig.emitOpened(channel);
  rig.emitText(channel, refusal("device offline"));
  CHECK(messageOf(rig.firstOf<DisplaysListed>()) == "device offline");
  CHECK(rig.countOf<io::Close>(channel) == 1U);
}

TEST_CASE("MirrorHubUpdate: a second list cancels the first") {
  Rig rig;
  rig << HubListDisplays{MIRROR, "R1", 7U};
  const uint32_t first = rig.lastOpen();
  rig.accept(first);
  rig.clear();
  rig << HubListDisplays{MIRROR, "R1", 8U};

  const std::vector<DisplaysListed> listed = rig.eventsOf<DisplaysListed>();
  REQUIRE(listed.size() == 1U);
  CHECK(listed[0].ticket == 7U);
  CHECK(messageOf(&listed[0]) == "the listing was cancelled");
  CHECK(rig.countOf<io::Close>(first) == 1U);
  CHECK(rig.timerCancelled(first + 1U));
  CHECK(rig.lastOpen() != first);
  const auto& listing = rig.state().mirrors.at(MIRROR).listing;
  CHECK((listing.has_value() && listing->ticket == 8U));
}

TEST_CASE("MirrorHubUpdate: a list that takes too long is an error") {
  Rig rig;
  rig << HubListDisplays{MIRROR, "R1", 7U};
  const uint32_t channel = rig.lastOpen();
  rig.accept(channel);
  rig.fire(channel + 1U);

  CHECK(messageOf(rig.firstOf<DisplaysListed>()) ==
        "the device did not list its displays in time");
  CHECK(rig.countOf<io::Close>(channel) == 1U);
}

// The shell commands.

TEST_CASE("MirrorHubUpdate: shell commands run one after the other") {
  Rig rig;
  rig << HubShell{MIRROR, "R1", "first", false, 0U, {}}
      << HubShell{MIRROR, "R1", "second", false, 0U, {}}
      << HubShell{MIRROR, "R1", "third", false, 0U, {}};
  // The second starts only when the first has ended.
  CHECK(rig.openedCount() == 1U);
  const uint32_t one = rig.lastOpen();
  CHECK(rig.timerStarted(one + 1U) == times().shellLimit);
  rig.accept(one);
  CHECK(rig.sentOn(one) ==
        request("host:transport:R1") + request("shell:first"));
  rig.emitText(one, "done\n");
  CHECK(rig.openedCount() == 1U);
  rig.emitClosed(one);

  CHECK(rig.openedCount() == 2U);
  const uint32_t two = rig.lastOpen();
  CHECK(two != one);
  CHECK(rig.countOf<io::Close>(one) == 1U);
  CHECK(rig.timerCancelled(one + 1U));
  rig.accept(two);
  CHECK(rig.sentOn(two) ==
        request("host:transport:R1") + request("shell:second"));
  rig.emitClosed(two);

  CHECK(rig.openedCount() == 3U);
  const uint32_t three = rig.lastOpen();
  rig.accept(three);
  CHECK(rig.sentOn(three) ==
        request("host:transport:R1") + request("shell:third"));
  rig.emitClosed(three);
  CHECK(rig.openedCount() == 3U);
  // The output of such a command is only logged.
  CHECK(rig.news.empty());
}

TEST_CASE(
    "MirrorHubUpdate: exec tells what the command wrote, with its ticket") {
  Rig rig;
  rig << HubShell{MIRROR, "R1", "getprop a",
                  true,   5U,   std::chrono::milliseconds(500)};
  const uint32_t channel = rig.lastOpen();
  CHECK(rig.timerStarted(channel + 1U) == std::chrono::milliseconds(500));
  rig.accept(channel);
  rig.emitText(channel, "hel");
  rig.emitText(channel, "lo\n");
  CHECK(rig.eventCount<ShellDone>() == 0U);
  rig.emitClosed(channel);

  const auto* const done = rig.firstOf<ShellDone>();
  REQUIRE(done != nullptr);
  CHECK(done->ticket == 5U);
  CHECK(done->status == SHELL_STATUS_OK);
  CHECK(done->output == "hello\n");
  CHECK(rig.countOf<io::Close>(channel) == 1U);
}

TEST_CASE("MirrorHubUpdate: exec that is too slow ends with a timeout") {
  Rig rig;
  rig << HubShell{MIRROR, "R1", "sleep 5",
                  true,   6U,   std::chrono::milliseconds(100)};
  const uint32_t channel = rig.lastOpen();
  rig.accept(channel);
  rig.emitText(channel, "part");  // it never ends
  rig.fire(channel + 1U);

  const auto* const done = rig.firstOf<ShellDone>();
  REQUIRE(done != nullptr);
  CHECK(done->ticket == 6U);
  CHECK(done->status == SHELL_STATUS_TIMEOUT);
  CHECK(done->output.empty());
  CHECK(rig.countOf<io::Close>(channel) == 1U);
}

TEST_CASE("MirrorHubUpdate: the time of exec counts from its start") {
  Rig rig;
  rig << HubShell{MIRROR, "R1", "first", false, 0U, {}}
      << HubShell{MIRROR, "R1", "second",
                  true,   8U,   std::chrono::milliseconds(300)};
  const uint32_t one = rig.lastOpen();
  // The second waits, and its timer has not started.
  CHECK(rig.openedCount() == 1U);
  CHECK(rig.state().mirrors.at(MIRROR).commands.back().base == 0U);
  CHECK(rig.timerStarts(one + 1U) == 1U);
  CHECK(rig.timerStarted(one + 1U) == times().shellLimit);

  rig.accept(one);
  rig.clear();
  rig.emitClosed(one);
  const uint32_t two = rig.lastOpen();
  CHECK(rig.timerStarted(two + 1U) == std::chrono::milliseconds(300));
  rig.accept(two);
  rig.emitText(two, "ok");
  rig.emitClosed(two);
  const auto* const done = rig.firstOf<ShellDone>();
  REQUIRE(done != nullptr);
  CHECK(done->output == "ok");
}

TEST_CASE("MirrorHubUpdate: a long output of exec is cut") {
  Rig rig;
  rig << HubShell{MIRROR, "R1", "cat big",
                  true,   9U,   std::chrono::milliseconds(500)};
  const uint32_t channel = rig.lastOpen();
  rig.accept(channel);
  rig.emitText(channel, std::string(Hub::MOST_ANSWER + 100U, 'x'));

  const auto* const done = rig.firstOf<ShellDone>();
  REQUIRE(done != nullptr);
  CHECK(done->status == SHELL_STATUS_OK);
  CHECK(done->output.size() == Hub::MOST_ANSWER);
  CHECK(rig.countOf<io::Close>(channel) == 1U);
}

TEST_CASE("MirrorHubUpdate: exec of a command that cannot start fails") {
  Rig rig;
  rig << HubShell{MIRROR, "R1", "ls", true, 4U, std::chrono::milliseconds(500)};
  const uint32_t channel = rig.lastOpen();
  rig.emitOpened(channel);
  rig.emitText(channel, refusal("device offline"));

  const auto* const done = rig.firstOf<ShellDone>();
  REQUIRE(done != nullptr);
  CHECK(done->ticket == 4U);
  CHECK(done->status == SHELL_STATUS_FAILED);
  CHECK(done->output.empty());
}

TEST_CASE("MirrorHubUpdate: exec of a command with a broken connection fails") {
  Rig rig;
  rig << HubShell{MIRROR, "R1", "ls", true, 4U, std::chrono::milliseconds(500)};
  const uint32_t channel = rig.lastOpen();
  rig.accept(channel);
  rig.emitText(channel, "some");
  rig.emitClosed(channel, base::Error{base::ERROR_CODE_IO, "reset"});
  const auto* const done = rig.firstOf<ShellDone>();
  REQUIRE(done != nullptr);
  CHECK(done->status == SHELL_STATUS_FAILED);
}

// A mirror that leaves.

TEST_CASE(
    "MirrorHubUpdate: a mirror that leaves ends all its work, with no news") {
  Rig rig;
  const uint32_t base = rig.running(PORTRAIT);
  rig << HubListDisplays{MIRROR, "R1", 1U};
  const uint32_t listing = rig.lastOpen();
  rig << HubShell{MIRROR, "R1", "ls", false, 0U, {}};
  const uint32_t command = rig.lastOpen();
  const uint32_t stream = [&] {
    rig << HubOpenStream{MIRROR, STREAM, "R1", {STREAM_KIND_TCP, "", 80U}};
    return rig.lastOpen();
  }();
  const uint32_t copy = beginCopy(rig, 3U, memory(std::vector<std::byte>(4U)));
  rig.clear();

  rig << HubLeave{MIRROR};
  CHECK(rig.news.empty());
  CHECK(rig.runEnded(base));
  for (const uint32_t channel : {listing, command, stream, copy}) {
    CHECK(rig.countOf<io::Close>(channel) == 1U);
    CHECK(rig.timerCancelled(channel + 1U));
  }
  CHECK_FALSE(rig.state().mirrors.contains(MIRROR));

  // Later events of its channels are ignored.
  rig.clear();
  rig.emitClosed(base + Hub::CHANNEL_VIDEO);
  rig.emitText(listing, "x");
  rig.emitClosed(stream);
  rig.fire(base + Hub::TIMER_GRACE);
  rig.fire(command + 1U);
  CHECK(rig.news.empty());
  CHECK(rig.effects.empty());
}

TEST_CASE("MirrorHubUpdate: a mirror that leaves while the decoder is out") {
  Rig rig;
  const uint32_t base = rig.running(WIDE);
  rig.hold = true;
  rig.emitText(base + Hub::CHANNEL_VIDEO,
               packet(CONFIG, 0U, config()) + packet(KEY, 1U, "K0"));
  rig << HubLeave{MIRROR};
  rig.clear();
  rig.release();
  CHECK(rig.news.empty());
  CHECK(rig.effects.empty());
  CHECK(rig.decoder.packets.size() == 1U);
}

TEST_CASE(
    "MirrorHubUpdate: a mirror that leaves in the queue lets the next go") {
  Rig rig;
  FakeDecoder other;
  rig << HubJoin{OTHER, &other};
  rig.start(1U, MIRROR);
  const uint32_t second = rig.start(2U, OTHER);
  rig << HubLeave{MIRROR};

  CHECK(rig.eventCount<Stopped>(MIRROR) == 0U);
  CHECK(rig.kinds(OTHER) == std::vector<std::string>{"pushing"});
  CHECK(rig.openedEver(second + Hub::CHANNEL_PUSH) == 1U);
}

// The streams of the plugins.

TEST_CASE("MirrorHubUpdate: a process asks for the features, then opens raw") {
  Rig rig;
  rig << HubOpenStream{
      MIRROR, STREAM, "R1", {STREAM_KIND_PROCESS, "logcat", 0U}};
  const uint32_t channel = rig.lastOpen();
  CHECK(rig.timerStarted(channel + 1U) == times().reply);
  rig.emitOpened(channel);
  CHECK(rig.sentOn(channel) == request("host-serial:R1:features"));
  rig.emitText(channel, "OKAY");
  CHECK(rig.openedEver(channel) == 1U);
  rig.emitText(channel, "0010cmd,shell_v2");  // the answer, cut in two
  CHECK(rig.openedEver(channel) == 1U);

  rig.clear();
  rig.emitText(channel, ",abb");
  CHECK(rig.countOf<io::Close>(channel) == 1U);
  CHECK(rig.countOf<io::Open>(channel) == 1U);
  rig.accept(channel);
  CHECK(rig.sentOn(channel) ==
        request("host:transport:R1") + request("shell,v2,raw:logcat"));

  const auto opened = rig.newsOf<HubStreamOpened>();
  REQUIRE(opened.size() == 1U);
  CHECK(opened[0].mirror == MIRROR);
  CHECK(opened[0].stream == STREAM);
  CHECK(opened[0].separate);
  CHECK(rig.timerCancelled(channel + 1U));
}

TEST_CASE("MirrorHubUpdate: a process with shell protocol 2 gives its parts") {
  Rig rig;
  const uint32_t channel = openProcess(rig, true);
  rig.clear();
  rig.emitText(channel, shellPacket(adb::SHELL_PACKET_ID_STDOUT, "hello") +
                            shellPacket(adb::SHELL_PACKET_ID_STDERR, "oops"));

  const auto outputs = rig.newsOf<HubStreamOutput>();
  REQUIRE(outputs.size() == 2U);
  CHECK(outputs[0].stream == STREAM);
  CHECK(outputs[0].output == STREAM_OUTPUT_STDOUT);
  CHECK(textOf(outputs[0].bytes) == "hello");
  CHECK(outputs[1].output == STREAM_OUTPUT_STDERR);
  CHECK(textOf(outputs[1].bytes) == "oops");

  // A packet that comes in two pieces is told when it is whole.
  rig.clear();
  const std::string more = shellPacket(adb::SHELL_PACKET_ID_STDOUT, "again");
  rig.emitText(channel, more.substr(0U, 3U));
  CHECK(rig.newsOf<HubStreamOutput>().empty());
  rig.emitText(channel, more.substr(3U));
  REQUIRE(rig.newsOf<HubStreamOutput>().size() == 1U);

  // The exit code, then the end.
  rig.clear();
  rig.emitText(channel, shellPacket(adb::SHELL_PACKET_ID_EXIT, "\x03"));
  const auto exited = rig.newsOf<HubStreamExited>();
  REQUIRE(exited.size() == 1U);
  CHECK(exited[0].code == 3);
  const auto ended = rig.newsOf<HubStreamEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].stream == STREAM);
  CHECK(ended[0].fault == STREAM_FAULT_NONE);
  CHECK(rig.countOf<io::Close>(channel) == 1U);
  CHECK(rig.timerCancelled(channel + 1U));
  CHECK(rig.state().mirrors.at(MIRROR).streams.empty());
}

TEST_CASE("MirrorHubUpdate: input goes to the process as packets") {
  Rig rig;
  const uint32_t channel = openProcess(rig, true);
  rig.clear();
  rig << HubStreamWrite{MIRROR, STREAM, "in", false};
  CHECK(rig.sentOn(channel) == shellPacket(adb::SHELL_PACKET_ID_STDIN, "in"));
  CHECK(rig.timerStarted(channel + 1U) == times().streamWrite);
  CHECK(rig.newsOf<HubStreamSent>().empty());

  rig.clear();
  rig.emitSent(channel);
  CHECK(rig.newsOf<HubStreamSent>().size() == 1U);
  CHECK(rig.timerCancelled(channel + 1U));

  // The end of the input is a packet too.
  rig.clear();
  rig << HubStreamWrite{MIRROR, STREAM, "", true};
  CHECK(rig.sentOn(channel) ==
        shellPacket(adb::SHELL_PACKET_ID_CLOSE_STDIN, ""));
  rig.clear();
  rig << HubStreamWrite{MIRROR, STREAM, "x", true};
  CHECK(rig.sentOn(channel).empty());  // the write before has not ended
}

TEST_CASE("MirrorHubUpdate: input and its end go together") {
  Rig rig;
  const uint32_t channel = openProcess(rig, true);
  rig.clear();
  rig << HubStreamWrite{MIRROR, STREAM, "last", true};
  CHECK(rig.sentOn(channel) ==
        shellPacket(adb::SHELL_PACKET_ID_STDIN, "last") +
            shellPacket(adb::SHELL_PACKET_ID_CLOSE_STDIN, ""));
}

TEST_CASE("MirrorHubUpdate: the next input goes after the last was written") {
  Rig rig;
  const uint32_t channel = openProcess(rig, true);
  rig.clear();
  rig << HubStreamWrite{MIRROR, STREAM, "a", false}
      << HubStreamWrite{MIRROR, STREAM, "b", false}
      << HubStreamWrite{MIRROR, STREAM, "c", false};
  CHECK(rig.sentOn(channel) == shellPacket(adb::SHELL_PACKET_ID_STDIN, "a"));

  rig.clear();
  rig.emitSent(channel);
  // What waited goes together, and nothing is told as written yet.
  CHECK(rig.sentOn(channel) == shellPacket(adb::SHELL_PACKET_ID_STDIN, "bc"));
  CHECK(rig.newsOf<HubStreamSent>().empty());
  rig.clear();
  rig.emitSent(channel);
  CHECK(rig.newsOf<HubStreamSent>().size() == 1U);
}

TEST_CASE("MirrorHubUpdate: input that comes before the stream opens waits") {
  Rig rig;
  rig << HubOpenStream{MIRROR, STREAM, "R1", {STREAM_KIND_PROCESS, "cat", 0U}};
  const uint32_t channel = rig.lastOpen();
  rig << HubStreamWrite{MIRROR, STREAM, "early", false};
  CHECK(rig.sentOn(channel).empty());
  rig.emitOpened(channel);
  rig.emitText(channel, "OKAY");
  rig.emitText(channel, request("cmd,shell_v2"));  // the features
  rig.accept(channel);

  const std::string expected = shellPacket(adb::SHELL_PACKET_ID_STDIN, "early");
  CHECK(rig.sentOn(channel).ends_with(expected));
}

TEST_CASE("MirrorHubUpdate: with no shell protocol 2 the bytes pass raw") {
  Rig rig;
  const uint32_t channel = openProcess(rig, false);
  // The shell of the plain service, and a stream with no parts.
  CHECK(rig.sentOn(channel) == request("host-serial:R1:features") +
                                   request("host:transport:R1") +
                                   request("shell:logcat"));
  const auto opened = rig.newsOf<HubStreamOpened>();
  REQUIRE(opened.size() == 1U);
  CHECK_FALSE(opened[0].separate);

  rig.clear();
  rig.emitText(channel, "raw bytes");
  const auto outputs = rig.newsOf<HubStreamOutput>();
  REQUIRE(outputs.size() == 1U);
  CHECK(outputs[0].output == STREAM_OUTPUT_STDOUT);
  CHECK(textOf(outputs[0].bytes) == "raw bytes");

  rig.clear();
  rig << HubStreamWrite{MIRROR, STREAM, "in", false};
  CHECK(rig.sentOn(channel) == "in");
}

TEST_CASE("MirrorHubUpdate: a plain stream that ends gives no exit code") {
  Rig rig;
  const uint32_t channel = openProcess(rig, false);
  rig.clear();
  rig.emitClosed(channel);
  CHECK(rig.newsOf<HubStreamExited>().empty());
  const auto ended = rig.newsOf<HubStreamEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].fault == STREAM_FAULT_NONE);
  CHECK(rig.countOf<io::Close>(channel) == 1U);
}

TEST_CASE("MirrorHubUpdate: a stream to a TCP port opens it at once") {
  Rig rig;
  rig << HubOpenStream{MIRROR, STREAM, "R1", {STREAM_KIND_TCP, "", 5555U}};
  const uint32_t channel = rig.lastOpen();
  rig.accept(channel);
  CHECK(rig.sentOn(channel) ==
        request("host:transport:R1") + request("tcp:5555"));
  const auto opened = rig.newsOf<HubStreamOpened>();
  REQUIRE(opened.size() == 1U);
  CHECK_FALSE(opened[0].separate);
}

TEST_CASE("MirrorHubUpdate: a stream to a socket of the device opens it") {
  Rig rig;
  rig << HubOpenStream{
      MIRROR, STREAM, "R1", {STREAM_KIND_LOCAL_ABSTRACT, "my_socket", 0U}};
  const uint32_t channel = rig.lastOpen();
  rig.accept(channel);
  CHECK(rig.sentOn(channel) ==
        request("host:transport:R1") + request("localabstract:my_socket"));
}

TEST_CASE(
    "MirrorHubUpdate: a stream that does not open fails with the reason") {
  Rig rig;
  rig << HubOpenStream{MIRROR, STREAM, "R1", {STREAM_KIND_TCP, "", 9U}};
  const uint32_t channel = rig.lastOpen();
  rig.emitOpened(channel);
  rig.emitText(channel, "OKAY");
  rig.emitText(channel, refusal("connection refused"));

  const auto ended = rig.newsOf<HubStreamEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].fault == STREAM_FAULT_FAILED);
  CHECK(ended[0].message == "connection refused");
  CHECK(rig.countOf<io::Close>(channel) == 1U);
  CHECK(rig.newsOf<HubStreamOpened>().empty());
}

TEST_CASE("MirrorHubUpdate: a stream that is not answered in time fails") {
  Rig rig;
  rig << HubOpenStream{MIRROR, STREAM, "R1", {STREAM_KIND_TCP, "", 9U}};
  const uint32_t channel = rig.lastOpen();
  rig.fire(channel + 1U);
  const auto ended = rig.newsOf<HubStreamEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].fault == STREAM_FAULT_FAILED);
  CHECK(ended[0].message == "the adb server did not answer");
}

TEST_CASE(
    "MirrorHubUpdate: a write that is not taken in time fails the stream") {
  Rig rig;
  const uint32_t channel = openProcess(rig, true);
  rig << HubStreamWrite{MIRROR, STREAM, "in", false};
  rig.clear();
  rig.fire(channel + 1U);
  const auto ended = rig.newsOf<HubStreamEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].fault == STREAM_FAULT_FAILED);
  CHECK(ended[0].message == "the device did not take the bytes in time");
}

TEST_CASE(
    "MirrorHubUpdate: a connection that breaks ends the stream as failed") {
  Rig rig;
  const uint32_t channel = openProcess(rig, true);
  rig.clear();
  rig.emitClosed(channel, base::Error{base::ERROR_CODE_IO, "connection reset"});

  const auto ended = rig.newsOf<HubStreamEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].fault == STREAM_FAULT_FAILED);
  CHECK(ended[0].message == "connection reset");
}

TEST_CASE("MirrorHubUpdate: a stream whose other side closes it ends well") {
  Rig rig;
  rig << HubOpenStream{MIRROR, STREAM, "R1", {STREAM_KIND_TCP, "", 80U}};
  const uint32_t channel = rig.lastOpen();
  rig.accept(channel);
  rig.clear();
  rig.emitClosed(channel);
  const auto ended = rig.newsOf<HubStreamEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].fault == STREAM_FAULT_NONE);
}

TEST_CASE(
    "MirrorHubUpdate: a full stream pauses its channel, room resumes it") {
  Rig rig;
  const uint32_t channel = openProcess(rig, true);
  rig.clear();
  rig << HubStreamFill{MIRROR, STREAM, true};
  CHECK(rig.countOf<io::PauseRead>(channel) == 1U);
  CHECK(rig.countOf<io::ResumeRead>(channel) == 0U);
  rig << HubStreamFill{MIRROR, STREAM, false};
  CHECK(rig.countOf<io::ResumeRead>(channel) == 1U);
  CHECK(rig.news.empty());
}

TEST_CASE("MirrorHubUpdate: a stream that the app closes ends with no news") {
  Rig rig;
  const uint32_t channel = openProcess(rig, true);
  rig.clear();
  rig << HubStreamClose{MIRROR, STREAM};
  CHECK(rig.news.empty());
  CHECK(rig.countOf<io::Close>(channel) == 1U);
  CHECK(rig.timerCancelled(channel + 1U));
  CHECK(rig.state().mirrors.at(MIRROR).streams.empty());

  // Later events and calls of the stream are ignored.
  rig.clear();
  rig.emitText(channel, shellPacket(adb::SHELL_PACKET_ID_STDOUT, "late"));
  rig.emitClosed(channel);
  rig << HubStreamWrite{MIRROR, STREAM, "x", false}
      << HubStreamFill{MIRROR, STREAM, true};
  CHECK(rig.news.empty());
  CHECK(rig.effects.empty());
}

TEST_CASE("MirrorHubUpdate: two streams run side by side") {
  Rig rig;
  const uint32_t first = openProcess(rig, true);
  rig << HubOpenStream{MIRROR, STREAM + 1U, "R1", {STREAM_KIND_TCP, "", 80U}};
  const uint32_t second = rig.lastOpen();
  CHECK(second != first);
  rig.accept(second);
  rig.clear();
  rig.emitText(second, "tcp bytes");
  rig.emitText(first, shellPacket(adb::SHELL_PACKET_ID_STDOUT, "proc bytes"));

  const auto outputs = rig.newsOf<HubStreamOutput>();
  REQUIRE(outputs.size() == 2U);
  CHECK(outputs[0].stream == STREAM + 1U);
  CHECK(outputs[1].stream == STREAM);
}

TEST_CASE("MirrorHubUpdate: a stream of a number in use is not opened twice") {
  Rig rig;
  openProcess(rig, true);
  const size_t opened = rig.openedCount();
  rig << HubOpenStream{MIRROR, STREAM, "R1", {STREAM_KIND_TCP, "", 80U}};
  CHECK(rig.openedCount() == opened);
}

TEST_CASE(
    "MirrorHubUpdate: the end of the device work closes streams and copies") {
  Rig rig;
  const uint32_t base = rig.running(PORTRAIT);
  const uint32_t stream = openProcess(rig, true);
  const uint32_t copy = beginCopy(rig, 3U, memory(std::vector<std::byte>(4U)));
  rig.clear();
  rig << HubEndDeviceWork{MIRROR};

  CHECK(rig.news.empty());
  for (const uint32_t channel : {stream, copy}) {
    CHECK(rig.countOf<io::Close>(channel) == 1U);
    CHECK(rig.timerCancelled(channel + 1U));
  }
  CHECK(rig.state().mirrors.at(MIRROR).streams.empty());
  CHECK(rig.state().mirrors.at(MIRROR).copies.empty());
  // The mirror itself goes on.
  CHECK(rig.state().mirrors.at(MIRROR).run.has_value());
  CHECK(rig.countOf<io::Close>(base + Hub::CHANNEL_VIDEO) == 0U);

  rig.clear();
  rig.emitText(stream, "late");
  CHECK(rig.news.empty());
}

// The copies of the plugins.

TEST_CASE("MirrorHubUpdate: a file of 64 KiB and 5 bytes goes in two pieces") {
  Rig rig;
  rig.hold = true;
  const std::vector<std::byte> file(adb::SyncPush::MAX_DATA + 5U, std::byte{7});
  const uint32_t channel = beginCopy(rig, 3U, memory(file));
  CHECK(rig.timerStarted(channel + 1U) == times().copyLimit);
  rig.accept(channel);

  // The first piece is read on the file worker.
  REQUIRE(rig.held.size() == 1U);
  CHECK(rig.submitted == std::vector<io::ExecutorRole>{io::EXECUTOR_ROLE_FILE});
  rig.runHeld();
  const std::string head = request("host:transport:R1") + request("sync:");
  const std::string whole =
      textOf(adb::SyncPush::encode(TARGET_PATH, FILE_MODE, file, MODIFIED));
  const size_t firstPiece =
      std::string("SEND").size() + 4U + std::string(TARGET_PATH).size() +
      std::string(",493").size() + 8U + adb::SyncPush::MAX_DATA;
  CHECK(rig.sentOn(channel) == head + whole.substr(0U, firstPiece));
  // The second is read only after the first is written.
  CHECK(rig.held.empty());

  rig.emitSent(channel);
  REQUIRE(rig.held.size() == 1U);
  CHECK(rig.timerStarts(channel + 1U) == 2U);  // from the copy, and the piece
  rig.runHeld();
  // SEND once, two DATA, DONE last: what SyncPush::encode gives.
  CHECK(rig.sentOn(channel) == head + whole);
  CHECK(rig.newsOf<HubCopyEnded>().empty());

  rig.emitSent(channel);
  rig.emitText(channel, syncOkay());
  const auto ended = rig.newsOf<HubCopyEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].mirror == MIRROR);
  CHECK(ended[0].copy == 3U);
  CHECK(ended[0].status == PUSH_STATUS_OK);
  CHECK(rig.countOf<io::Close>(channel) == 1U);
  CHECK(rig.timerCancelled(channel + 1U));
}

TEST_CASE(
    "MirrorHubUpdate: a copy that the device refuses fails with its reason") {
  Rig rig;
  const uint32_t channel =
      beginCopy(rig, 3U, memory(std::vector<std::byte>(8U)));
  rig.accept(channel);
  rig.emitSent(channel);
  rig.emitText(channel, syncFail("no space left"));

  const auto ended = rig.newsOf<HubCopyEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].status == PUSH_STATUS_FAILED);
  CHECK(ended[0].message == "the device refused the file: no space left");
  CHECK(rig.countOf<io::Close>(channel) == 1U);
}

TEST_CASE("MirrorHubUpdate: a small file is one write: SEND, DATA and DONE") {
  Rig rig;
  const std::vector<std::byte> file = bytesOf("abc");
  const uint32_t channel = beginCopy(rig, 3U, memory(file));
  rig.accept(channel);
  CHECK(rig.sentOn(channel) ==
        request("host:transport:R1") + request("sync:") +
            textOf(
                adb::SyncPush::encode(TARGET_PATH, FILE_MODE, file, MODIFIED)));
}

TEST_CASE("MirrorHubUpdate: a file of no bytes is SEND and DONE") {
  Rig rig;
  const uint32_t channel = beginCopy(rig, 3U, memory({}));
  rig.accept(channel);
  CHECK(rig.sentOn(channel) == request("host:transport:R1") + request("sync:") +
                                   textOf(adb::SyncPush::encode(
                                       TARGET_PATH, FILE_MODE, {}, MODIFIED)));
  rig.emitSent(channel);
  rig.emitText(channel, syncOkay());
  const auto ended = rig.newsOf<HubCopyEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].status == PUSH_STATUS_OK);
}

TEST_CASE("MirrorHubUpdate: copies run one after the other") {
  Rig rig;
  const uint32_t first = beginCopy(rig, 1U, memory(bytesOf("one")));
  CHECK(rig.openedCount() == 1U);
  beginCopy(rig, 2U, memory(bytesOf("two")));
  CHECK(rig.openedCount() == 1U);  // the second waits

  rig.accept(first);
  rig.emitSent(first);
  rig.emitText(first, syncOkay());
  REQUIRE(rig.openedCount() == 2U);
  const uint32_t second = rig.lastOpen();
  CHECK(second != first);
  const auto one = rig.newsOf<HubCopyEnded>();
  REQUIRE(one.size() == 1U);
  CHECK(one[0].copy == 1U);

  rig.accept(second);
  rig.emitSent(second);
  rig.emitText(second, syncOkay());
  const auto both = rig.newsOf<HubCopyEnded>();
  REQUIRE(both.size() == 2U);
  CHECK(both[1].copy == 2U);
  CHECK(both[1].status == PUSH_STATUS_OK);
}

TEST_CASE("MirrorHubUpdate: a failed copy lets the next one go") {
  Rig rig;
  const uint32_t first = beginCopy(rig, 1U, memory(bytesOf("one")));
  beginCopy(rig, 2U, memory(bytesOf("two")));
  rig.emitOpened(first);
  rig.emitText(first, refusal("device offline"));
  const auto ended = rig.newsOf<HubCopyEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].status == PUSH_STATUS_FAILED);
  CHECK(ended[0].message == "device offline");
  CHECK(rig.openedCount() == 2U);
}

TEST_CASE("MirrorHubUpdate: a piece that reads empty fails the copy") {
  Rig rig;
  const uint32_t channel = beginCopy(rig, 3U, std::make_shared<BrokenSource>());
  rig.accept(channel);

  const auto ended = rig.newsOf<HubCopyEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].status == PUSH_STATUS_FAILED);
  CHECK(ended[0].message == "the file could not be read to the end");
  CHECK(rig.countOf<io::Close>(channel) == 1U);
}

TEST_CASE("MirrorHubUpdate: a copy that the device does not answer fails") {
  Rig rig;
  const uint32_t channel = beginCopy(rig, 3U, memory(bytesOf("abc")));
  rig.accept(channel);
  rig.fire(channel + 1U);
  const auto ended = rig.newsOf<HubCopyEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].status == PUSH_STATUS_FAILED);
  CHECK(ended[0].message == "the device did not answer to the copy");
}

TEST_CASE("MirrorHubUpdate: a copy that is cut fails with the reason") {
  Rig rig;
  const uint32_t channel = beginCopy(rig, 3U, memory(bytesOf("abc")));
  rig.accept(channel);
  rig.emitClosed(channel, base::Error{base::ERROR_CODE_IO, "reset"});
  const auto ended = rig.newsOf<HubCopyEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].message == "reset");
}

TEST_CASE(
    "MirrorHubUpdate: a piece that is read after its copy ended is dropped") {
  Rig rig;
  rig.hold = true;
  const uint32_t channel = beginCopy(rig, 3U, memory(bytesOf("abc")));
  rig.accept(channel);
  REQUIRE(rig.held.size() == 1U);
  rig << HubEndDeviceWork{MIRROR};
  rig.clear();
  rig.runHeld();
  CHECK(rig.news.empty());
  CHECK(rig.effects.empty());
}

}  // namespace iv::scrcpy
