// The device jobs alone, with no loop: the test gives the events of the
// channels and the timers, and looks at what the update asks for and tells.
// The tasks run at once, or wait until the test lets them run.
// AdbDeviceJobsClientTest checks the hub on a router.

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <format>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "iv/adb/ShellPacket.h"
#include "iv/adb/SyncPush.h"
#include "iv/adbdevicejobs/AdbDeviceJobsUpdate.h"
#include "iv/base/ByteSource.h"
#include "iv/base/Error.h"
#include "iv/io/Effect.h"
#include "iv/io/Reply.h"
#include "iv/mvu/Overloaded.h"
#include "iv/ports/Executor.h"

namespace iv::adbdevicejobs {
namespace {

using Hub = AdbDeviceJobsUpdate;
using Out = Hub::Out;

constexpr uint32_t CLIENT = 1U;
constexpr uint32_t OTHER = 2U;
constexpr uint32_t STREAM = 5U;
constexpr uint32_t MODIFIED = 1700000000U;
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

// A packet of shell protocol 2.
std::string shellPacket(const adb::ShellPacketId i_id,
                        const std::string_view i_text) {
  return textOf(adb::ShellPacket::encode(i_id, bytesOf(i_text)));
}

JobTimes times() {
  JobTimes out;
  out.shellLimit = std::chrono::milliseconds(3000);
  out.streamWrite = std::chrono::milliseconds(4000);
  out.copyLimit = std::chrono::milliseconds(5000);
  out.reply = std::chrono::milliseconds(6000);
  return out;
}

// What the tasks post, until the test gives it to the update.
class Mailbox final : public io::ReplyTarget<AdbDeviceJobsMsg> {
 public:
  void post(AdbDeviceJobsMsg i_msg) override {
    messages.push_back(std::move(i_msg));
  }

  std::deque<AdbDeviceJobsMsg> messages;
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

// One update, and what its steps gave since the last clear.
class Rig {
 public:
  Rig()
      : m_mailbox(std::make_shared<Mailbox>()),
        m_state(Hub::initial(io::Reply<AdbDeviceJobsMsg>(m_mailbox), times())) {
    *this << JobsJoin{CLIENT};
  }

  Rig& operator<<(AdbDeviceJobsMsg i_msg) {
    step(std::move(i_msg));
    return settle();
  }

  // Gives the update what the tasks posted, until nothing is left.
  Rig& settle() {
    while (!m_mailbox->messages.empty()) {
      AdbDeviceJobsMsg next = std::move(m_mailbox->messages.front());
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

  // The tasks.

  // Runs the oldest task that waits.
  Rig& runHeld() {
    REQUIRE_FALSE(held.empty());
    const std::unique_ptr<ports::Task> task = std::move(held.front());
    held.pop_front();
    task->run();
    return settle();
  }

  // What the update gave.

  void clear() {
    effects.clear();
    news.clear();
    submitted.clear();
  }

  const AdbDeviceJobsState& state() const { return m_state; }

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

  // The news of a kind, since clear.
  template <class News>
  std::vector<News> newsOf() const {
    std::vector<News> found;
    for (const AdbDeviceJobsNews& one : news) {
      if (const auto* const item = std::get_if<News>(&one)) {
        found.push_back(*item);
      }
    }
    return found;
  }

  // The first answer of a command of the client, or null. It stays until the
  // news change.
  const ShellDone* firstDone(const uint32_t i_client = CLIENT) const {
    for (const AdbDeviceJobsNews& one : news) {
      const auto* const item = std::get_if<JobsShellDone>(&one);
      if (item != nullptr && item->client == i_client) {
        return &item->done;
      }
    }
    return nullptr;
  }

  size_t doneCount() const { return newsOf<JobsShellDone>().size(); }

  bool hold = false;  // the tasks wait for runHeld
  std::deque<std::unique_ptr<ports::Task>> held;
  std::vector<io::Effect> effects;  // but the tasks
  std::vector<io::ExecutorRole> submitted;
  std::vector<AdbDeviceJobsNews> news;

 private:
  void step(AdbDeviceJobsMsg i_msg) {
    auto result = Hub::apply(std::move(m_state), std::move(i_msg));
    m_state = std::move(result.state);
    for (Out& out : result.out) {
      std::visit(
          mvu::Overloaded{
              [this](io::Effect& i_effect) { perform(std::move(i_effect)); },
              [this](AdbDeviceJobsNews& i_news) {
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
  AdbDeviceJobsState m_state;
  std::vector<uint32_t> m_opened;
};

// A stream of a process that is open, with or without shell protocol 2.
// Gives its channel.
uint32_t openProcess(Rig& o_rig, const bool i_shellV2) {
  o_rig << JobsOpenStream{
      CLIENT, STREAM, "R1", {STREAM_KIND_PROCESS, "logcat", 0U}};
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
  o_rig << JobsPush{CLIENT,      i_copy,    "R1",    std::move(i_data),
                    TARGET_PATH, FILE_MODE, MODIFIED};
  return o_rig.lastOpen();
}

std::shared_ptr<const base::ByteSource> memory(
    const std::vector<std::byte>& i_bytes) {
  return std::make_shared<base::MemorySource>(i_bytes);
}

}  // namespace

// The shell commands.

TEST_CASE("AdbDeviceJobsUpdate: shell commands run one after the other") {
  Rig rig;
  rig << JobsShell{CLIENT, "R1", "first", false, 0U, {}}
      << JobsShell{CLIENT, "R1", "second", false, 0U, {}}
      << JobsShell{CLIENT, "R1", "third", false, 0U, {}};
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
    "AdbDeviceJobsUpdate: exec tells what the command wrote, with its ticket") {
  Rig rig;
  rig << JobsShell{CLIENT, "R1", "getprop a",
                   true,   5U,   std::chrono::milliseconds(500)};
  const uint32_t channel = rig.lastOpen();
  CHECK(rig.timerStarted(channel + 1U) == std::chrono::milliseconds(500));
  rig.accept(channel);
  rig.emitText(channel, "hel");
  rig.emitText(channel, "lo\n");
  CHECK(rig.doneCount() == 0U);
  rig.emitClosed(channel);

  const auto* const done = rig.firstDone();
  REQUIRE(done != nullptr);
  CHECK(done->ticket == 5U);
  CHECK(done->status == SHELL_STATUS_OK);
  CHECK(done->output == "hello\n");
  CHECK(rig.countOf<io::Close>(channel) == 1U);
}

TEST_CASE("AdbDeviceJobsUpdate: exec that is too slow ends with a timeout") {
  Rig rig;
  rig << JobsShell{CLIENT, "R1", "sleep 5",
                   true,   6U,   std::chrono::milliseconds(100)};
  const uint32_t channel = rig.lastOpen();
  rig.accept(channel);
  rig.emitText(channel, "part");  // it never ends
  rig.fire(channel + 1U);

  const auto* const done = rig.firstDone();
  REQUIRE(done != nullptr);
  CHECK(done->ticket == 6U);
  CHECK(done->status == SHELL_STATUS_TIMEOUT);
  CHECK(done->output.empty());
  CHECK(rig.countOf<io::Close>(channel) == 1U);
}

TEST_CASE("AdbDeviceJobsUpdate: the time of exec counts from its start") {
  Rig rig;
  rig << JobsShell{CLIENT, "R1", "first", false, 0U, {}}
      << JobsShell{CLIENT, "R1", "second",
                   true,   8U,   std::chrono::milliseconds(300)};
  const uint32_t one = rig.lastOpen();
  // The second waits, and its timer has not started.
  CHECK(rig.openedCount() == 1U);
  CHECK(rig.state().clients.at(CLIENT).commands.back().base == 0U);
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
  const auto* const done = rig.firstDone();
  REQUIRE(done != nullptr);
  CHECK(done->output == "ok");
}

TEST_CASE("AdbDeviceJobsUpdate: a long output of exec is cut") {
  Rig rig;
  rig << JobsShell{CLIENT, "R1", "cat big",
                   true,   9U,   std::chrono::milliseconds(500)};
  const uint32_t channel = rig.lastOpen();
  rig.accept(channel);
  rig.emitText(channel, std::string(Hub::MOST_ANSWER + 100U, 'x'));

  const auto* const done = rig.firstDone();
  REQUIRE(done != nullptr);
  CHECK(done->status == SHELL_STATUS_OK);
  CHECK(done->output.size() == Hub::MOST_ANSWER);
  CHECK(rig.countOf<io::Close>(channel) == 1U);
}

TEST_CASE("AdbDeviceJobsUpdate: exec of a command that cannot start fails") {
  Rig rig;
  rig << JobsShell{CLIENT, "R1", "ls",
                   true,   4U,   std::chrono::milliseconds(500)};
  const uint32_t channel = rig.lastOpen();
  rig.emitOpened(channel);
  rig.emitText(channel, refusal("device offline"));

  const auto* const done = rig.firstDone();
  REQUIRE(done != nullptr);
  CHECK(done->ticket == 4U);
  CHECK(done->status == SHELL_STATUS_FAILED);
  CHECK(done->output.empty());
}

TEST_CASE(
    "AdbDeviceJobsUpdate: exec of a command with a broken connection fails") {
  Rig rig;
  rig << JobsShell{CLIENT, "R1", "ls",
                   true,   4U,   std::chrono::milliseconds(500)};
  const uint32_t channel = rig.lastOpen();
  rig.accept(channel);
  rig.emitText(channel, "some");
  rig.emitClosed(channel, base::Error{base::ERROR_CODE_IO, "reset"});
  const auto* const done = rig.firstDone();
  REQUIRE(done != nullptr);
  CHECK(done->status == SHELL_STATUS_FAILED);
}

// A client that leaves, or whose device changes.

TEST_CASE("AdbDeviceJobsUpdate: a client that leaves ends all its work") {
  Rig rig;
  rig << JobsShell{CLIENT, "R1", "ls", false, 0U, {}};
  const uint32_t command = rig.lastOpen();
  const uint32_t stream = [&] {
    rig << JobsOpenStream{CLIENT, STREAM, "R1", {STREAM_KIND_TCP, "", 80U}};
    return rig.lastOpen();
  }();
  const uint32_t copy = beginCopy(rig, 3U, memory(std::vector<std::byte>(4U)));
  rig.clear();

  rig << JobsLeave{CLIENT};
  CHECK(rig.news.empty());
  for (const uint32_t channel : {command, stream, copy}) {
    CHECK(rig.countOf<io::Close>(channel) == 1U);
    CHECK(rig.timerCancelled(channel + 1U));
  }
  CHECK_FALSE(rig.state().clients.contains(CLIENT));

  // Later events of its channels are ignored.
  rig.clear();
  rig.emitClosed(stream);
  rig.fire(command + 1U);
  CHECK(rig.news.empty());
  CHECK(rig.effects.empty());
}

TEST_CASE("AdbDeviceJobsUpdate: two clients have their own queues") {
  Rig rig;
  rig << JobsJoin{OTHER};
  rig << JobsShell{CLIENT, "R1", "first", false, 0U, {}};
  rig << JobsShell{OTHER, "R2", "second", false, 0U, {}};
  // Each client's command runs: the queues are apart.
  CHECK(rig.openedCount() == 2U);
  rig << JobsEndClient{OTHER};
  CHECK(rig.state().clients.at(CLIENT).commands.size() == 1U);
}

TEST_CASE(
    "AdbDeviceJobsUpdate: work of a client that is not there is dropped") {
  Rig rig;
  rig << JobsShell{OTHER, "R1", "ls", true, 3U, std::chrono::milliseconds(10)};
  rig << JobsOpenStream{OTHER, STREAM, "R1", {STREAM_KIND_TCP, "", 80U}};
  CHECK(rig.openedCount() == 0U);
  CHECK(rig.news.empty());
}

TEST_CASE(
    "AdbDeviceJobsUpdate: a process asks for the features, then opens raw") {
  Rig rig;
  rig << JobsOpenStream{
      CLIENT, STREAM, "R1", {STREAM_KIND_PROCESS, "logcat", 0U}};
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

  const auto opened = rig.newsOf<JobsStreamOpened>();
  REQUIRE(opened.size() == 1U);
  CHECK(opened[0].client == CLIENT);
  CHECK(opened[0].stream == STREAM);
  CHECK(opened[0].separate);
  CHECK(rig.timerCancelled(channel + 1U));
}

TEST_CASE(
    "AdbDeviceJobsUpdate: a process with shell protocol 2 gives its parts") {
  Rig rig;
  const uint32_t channel = openProcess(rig, true);
  rig.clear();
  rig.emitText(channel, shellPacket(adb::SHELL_PACKET_ID_STDOUT, "hello") +
                            shellPacket(adb::SHELL_PACKET_ID_STDERR, "oops"));

  const auto outputs = rig.newsOf<JobsStreamOutput>();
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
  CHECK(rig.newsOf<JobsStreamOutput>().empty());
  rig.emitText(channel, more.substr(3U));
  REQUIRE(rig.newsOf<JobsStreamOutput>().size() == 1U);

  // The exit code, then the end.
  rig.clear();
  rig.emitText(channel, shellPacket(adb::SHELL_PACKET_ID_EXIT, "\x03"));
  const auto exited = rig.newsOf<JobsStreamExited>();
  REQUIRE(exited.size() == 1U);
  CHECK(exited[0].code == 3);
  const auto ended = rig.newsOf<JobsStreamEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].stream == STREAM);
  CHECK(ended[0].fault == STREAM_FAULT_NONE);
  CHECK(rig.countOf<io::Close>(channel) == 1U);
  CHECK(rig.timerCancelled(channel + 1U));
  CHECK(rig.state().clients.at(CLIENT).streams.empty());
}

TEST_CASE("AdbDeviceJobsUpdate: input goes to the process as packets") {
  Rig rig;
  const uint32_t channel = openProcess(rig, true);
  rig.clear();
  rig << JobsStreamWrite{CLIENT, STREAM, "in", false};
  CHECK(rig.sentOn(channel) == shellPacket(adb::SHELL_PACKET_ID_STDIN, "in"));
  CHECK(rig.timerStarted(channel + 1U) == times().streamWrite);
  CHECK(rig.newsOf<JobsStreamSent>().empty());

  rig.clear();
  rig.emitSent(channel);
  CHECK(rig.newsOf<JobsStreamSent>().size() == 1U);
  CHECK(rig.timerCancelled(channel + 1U));

  // The end of the input is a packet too.
  rig.clear();
  rig << JobsStreamWrite{CLIENT, STREAM, "", true};
  CHECK(rig.sentOn(channel) ==
        shellPacket(adb::SHELL_PACKET_ID_CLOSE_STDIN, ""));
  rig.clear();
  rig << JobsStreamWrite{CLIENT, STREAM, "x", true};
  CHECK(rig.sentOn(channel).empty());  // the write before has not ended
}

TEST_CASE("AdbDeviceJobsUpdate: input and its end go together") {
  Rig rig;
  const uint32_t channel = openProcess(rig, true);
  rig.clear();
  rig << JobsStreamWrite{CLIENT, STREAM, "last", true};
  CHECK(rig.sentOn(channel) ==
        shellPacket(adb::SHELL_PACKET_ID_STDIN, "last") +
            shellPacket(adb::SHELL_PACKET_ID_CLOSE_STDIN, ""));
}

TEST_CASE(
    "AdbDeviceJobsUpdate: the next input goes after the last was written") {
  Rig rig;
  const uint32_t channel = openProcess(rig, true);
  rig.clear();
  rig << JobsStreamWrite{CLIENT, STREAM, "a", false}
      << JobsStreamWrite{CLIENT, STREAM, "b", false}
      << JobsStreamWrite{CLIENT, STREAM, "c", false};
  CHECK(rig.sentOn(channel) == shellPacket(adb::SHELL_PACKET_ID_STDIN, "a"));

  rig.clear();
  rig.emitSent(channel);
  // What waited goes together, and nothing is told as written yet.
  CHECK(rig.sentOn(channel) == shellPacket(adb::SHELL_PACKET_ID_STDIN, "bc"));
  CHECK(rig.newsOf<JobsStreamSent>().empty());
  rig.clear();
  rig.emitSent(channel);
  CHECK(rig.newsOf<JobsStreamSent>().size() == 1U);
}

TEST_CASE(
    "AdbDeviceJobsUpdate: input that comes before the stream opens waits") {
  Rig rig;
  rig << JobsOpenStream{CLIENT, STREAM, "R1", {STREAM_KIND_PROCESS, "cat", 0U}};
  const uint32_t channel = rig.lastOpen();
  rig << JobsStreamWrite{CLIENT, STREAM, "early", false};
  CHECK(rig.sentOn(channel).empty());
  rig.emitOpened(channel);
  rig.emitText(channel, "OKAY");
  rig.emitText(channel, request("cmd,shell_v2"));  // the features
  rig.accept(channel);

  const std::string expected = shellPacket(adb::SHELL_PACKET_ID_STDIN, "early");
  CHECK(rig.sentOn(channel).ends_with(expected));
}

TEST_CASE("AdbDeviceJobsUpdate: with no shell protocol 2 the bytes pass raw") {
  Rig rig;
  const uint32_t channel = openProcess(rig, false);
  // The shell of the plain service, and a stream with no parts.
  CHECK(rig.sentOn(channel) == request("host-serial:R1:features") +
                                   request("host:transport:R1") +
                                   request("shell:logcat"));
  const auto opened = rig.newsOf<JobsStreamOpened>();
  REQUIRE(opened.size() == 1U);
  CHECK_FALSE(opened[0].separate);

  rig.clear();
  rig.emitText(channel, "raw bytes");
  const auto outputs = rig.newsOf<JobsStreamOutput>();
  REQUIRE(outputs.size() == 1U);
  CHECK(outputs[0].output == STREAM_OUTPUT_STDOUT);
  CHECK(textOf(outputs[0].bytes) == "raw bytes");

  rig.clear();
  rig << JobsStreamWrite{CLIENT, STREAM, "in", false};
  CHECK(rig.sentOn(channel) == "in");
}

TEST_CASE("AdbDeviceJobsUpdate: a plain stream that ends gives no exit code") {
  Rig rig;
  const uint32_t channel = openProcess(rig, false);
  rig.clear();
  rig.emitClosed(channel);
  CHECK(rig.newsOf<JobsStreamExited>().empty());
  const auto ended = rig.newsOf<JobsStreamEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].fault == STREAM_FAULT_NONE);
  CHECK(rig.countOf<io::Close>(channel) == 1U);
}

TEST_CASE("AdbDeviceJobsUpdate: a stream to a TCP port opens it at once") {
  Rig rig;
  rig << JobsOpenStream{CLIENT, STREAM, "R1", {STREAM_KIND_TCP, "", 5555U}};
  const uint32_t channel = rig.lastOpen();
  rig.accept(channel);
  CHECK(rig.sentOn(channel) ==
        request("host:transport:R1") + request("tcp:5555"));
  const auto opened = rig.newsOf<JobsStreamOpened>();
  REQUIRE(opened.size() == 1U);
  CHECK_FALSE(opened[0].separate);
}

TEST_CASE("AdbDeviceJobsUpdate: a stream to a socket of the device opens it") {
  Rig rig;
  rig << JobsOpenStream{
      CLIENT, STREAM, "R1", {STREAM_KIND_LOCAL_ABSTRACT, "my_socket", 0U}};
  const uint32_t channel = rig.lastOpen();
  rig.accept(channel);
  CHECK(rig.sentOn(channel) ==
        request("host:transport:R1") + request("localabstract:my_socket"));
}

TEST_CASE(
    "AdbDeviceJobsUpdate: a stream that does not open fails with the reason") {
  Rig rig;
  rig << JobsOpenStream{CLIENT, STREAM, "R1", {STREAM_KIND_TCP, "", 9U}};
  const uint32_t channel = rig.lastOpen();
  rig.emitOpened(channel);
  rig.emitText(channel, "OKAY");
  rig.emitText(channel, refusal("connection refused"));

  const auto ended = rig.newsOf<JobsStreamEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].fault == STREAM_FAULT_FAILED);
  CHECK(ended[0].message == "connection refused");
  CHECK(rig.countOf<io::Close>(channel) == 1U);
  CHECK(rig.newsOf<JobsStreamOpened>().empty());
}

TEST_CASE("AdbDeviceJobsUpdate: a stream that is not answered in time fails") {
  Rig rig;
  rig << JobsOpenStream{CLIENT, STREAM, "R1", {STREAM_KIND_TCP, "", 9U}};
  const uint32_t channel = rig.lastOpen();
  rig.fire(channel + 1U);
  const auto ended = rig.newsOf<JobsStreamEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].fault == STREAM_FAULT_FAILED);
  CHECK(ended[0].message == "the adb server did not answer");
}

TEST_CASE(
    "AdbDeviceJobsUpdate: a write that is not taken in time fails the stream") {
  Rig rig;
  const uint32_t channel = openProcess(rig, true);
  rig << JobsStreamWrite{CLIENT, STREAM, "in", false};
  rig.clear();
  rig.fire(channel + 1U);
  const auto ended = rig.newsOf<JobsStreamEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].fault == STREAM_FAULT_FAILED);
  CHECK(ended[0].message == "the device did not take the bytes in time");
}

TEST_CASE(
    "AdbDeviceJobsUpdate: a connection that breaks ends the stream as failed") {
  Rig rig;
  const uint32_t channel = openProcess(rig, true);
  rig.clear();
  rig.emitClosed(channel, base::Error{base::ERROR_CODE_IO, "connection reset"});

  const auto ended = rig.newsOf<JobsStreamEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].fault == STREAM_FAULT_FAILED);
  CHECK(ended[0].message == "connection reset");
}

TEST_CASE(
    "AdbDeviceJobsUpdate: a stream whose other side closes it ends well") {
  Rig rig;
  rig << JobsOpenStream{CLIENT, STREAM, "R1", {STREAM_KIND_TCP, "", 80U}};
  const uint32_t channel = rig.lastOpen();
  rig.accept(channel);
  rig.clear();
  rig.emitClosed(channel);
  const auto ended = rig.newsOf<JobsStreamEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].fault == STREAM_FAULT_NONE);
}

TEST_CASE(
    "AdbDeviceJobsUpdate: a full stream pauses its channel, room resumes it") {
  Rig rig;
  const uint32_t channel = openProcess(rig, true);
  rig.clear();
  rig << JobsStreamFill{CLIENT, STREAM, true};
  CHECK(rig.countOf<io::PauseRead>(channel) == 1U);
  CHECK(rig.countOf<io::ResumeRead>(channel) == 0U);
  rig << JobsStreamFill{CLIENT, STREAM, false};
  CHECK(rig.countOf<io::ResumeRead>(channel) == 1U);
  CHECK(rig.news.empty());
}

TEST_CASE(
    "AdbDeviceJobsUpdate: a stream that the app closes ends with no news") {
  Rig rig;
  const uint32_t channel = openProcess(rig, true);
  rig.clear();
  rig << JobsStreamClose{CLIENT, STREAM};
  CHECK(rig.news.empty());
  CHECK(rig.countOf<io::Close>(channel) == 1U);
  CHECK(rig.timerCancelled(channel + 1U));
  CHECK(rig.state().clients.at(CLIENT).streams.empty());

  // Later events and calls of the stream are ignored.
  rig.clear();
  rig.emitText(channel, shellPacket(adb::SHELL_PACKET_ID_STDOUT, "late"));
  rig.emitClosed(channel);
  rig << JobsStreamWrite{CLIENT, STREAM, "x", false}
      << JobsStreamFill{CLIENT, STREAM, true};
  CHECK(rig.news.empty());
  CHECK(rig.effects.empty());
}

TEST_CASE("AdbDeviceJobsUpdate: two streams run side by side") {
  Rig rig;
  const uint32_t first = openProcess(rig, true);
  rig << JobsOpenStream{CLIENT, STREAM + 1U, "R1", {STREAM_KIND_TCP, "", 80U}};
  const uint32_t second = rig.lastOpen();
  CHECK(second != first);
  rig.accept(second);
  rig.clear();
  rig.emitText(second, "tcp bytes");
  rig.emitText(first, shellPacket(adb::SHELL_PACKET_ID_STDOUT, "proc bytes"));

  const auto outputs = rig.newsOf<JobsStreamOutput>();
  REQUIRE(outputs.size() == 2U);
  CHECK(outputs[0].stream == STREAM + 1U);
  CHECK(outputs[1].stream == STREAM);
}

TEST_CASE(
    "AdbDeviceJobsUpdate: a stream of a number in use is not opened twice") {
  Rig rig;
  openProcess(rig, true);
  const size_t opened = rig.openedCount();
  rig << JobsOpenStream{CLIENT, STREAM, "R1", {STREAM_KIND_TCP, "", 80U}};
  CHECK(rig.openedCount() == opened);
}

TEST_CASE(
    "AdbDeviceJobsUpdate: the end of the device work closes streams and "
    "copies") {
  Rig rig;
  const uint32_t stream = openProcess(rig, true);
  const uint32_t copy = beginCopy(rig, 3U, memory(std::vector<std::byte>(4U)));
  rig.clear();
  rig << JobsEndClient{CLIENT};

  CHECK(rig.news.empty());
  for (const uint32_t channel : {stream, copy}) {
    CHECK(rig.countOf<io::Close>(channel) == 1U);
    CHECK(rig.timerCancelled(channel + 1U));
  }
  CHECK(rig.state().clients.at(CLIENT).streams.empty());
  CHECK(rig.state().clients.at(CLIENT).copies.empty());

  rig.clear();
  rig.emitText(stream, "late");
  CHECK(rig.news.empty());
}

// The copies.

TEST_CASE(
    "AdbDeviceJobsUpdate: a file of 64 KiB and 5 bytes goes in two pieces") {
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
  CHECK(rig.newsOf<JobsCopyEnded>().empty());

  rig.emitSent(channel);
  rig.emitText(channel, syncOkay());
  const auto ended = rig.newsOf<JobsCopyEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].client == CLIENT);
  CHECK(ended[0].copy == 3U);
  CHECK(ended[0].status == PUSH_STATUS_OK);
  CHECK(rig.countOf<io::Close>(channel) == 1U);
  CHECK(rig.timerCancelled(channel + 1U));
}

TEST_CASE(
    "AdbDeviceJobsUpdate: a copy that the device refuses fails with its "
    "reason") {
  Rig rig;
  const uint32_t channel =
      beginCopy(rig, 3U, memory(std::vector<std::byte>(8U)));
  rig.accept(channel);
  rig.emitSent(channel);
  rig.emitText(channel, syncFail("no space left"));

  const auto ended = rig.newsOf<JobsCopyEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].status == PUSH_STATUS_FAILED);
  CHECK(ended[0].message == "the device refused the file: no space left");
  CHECK(rig.countOf<io::Close>(channel) == 1U);
}

TEST_CASE(
    "AdbDeviceJobsUpdate: a small file is one write: SEND, DATA and DONE") {
  Rig rig;
  const std::vector<std::byte> file = bytesOf("abc");
  const uint32_t channel = beginCopy(rig, 3U, memory(file));
  rig.accept(channel);
  CHECK(rig.sentOn(channel) ==
        request("host:transport:R1") + request("sync:") +
            textOf(
                adb::SyncPush::encode(TARGET_PATH, FILE_MODE, file, MODIFIED)));
}

TEST_CASE("AdbDeviceJobsUpdate: a file of no bytes is SEND and DONE") {
  Rig rig;
  const uint32_t channel = beginCopy(rig, 3U, memory({}));
  rig.accept(channel);
  CHECK(rig.sentOn(channel) == request("host:transport:R1") + request("sync:") +
                                   textOf(adb::SyncPush::encode(
                                       TARGET_PATH, FILE_MODE, {}, MODIFIED)));
  rig.emitSent(channel);
  rig.emitText(channel, syncOkay());
  const auto ended = rig.newsOf<JobsCopyEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].status == PUSH_STATUS_OK);
}

TEST_CASE("AdbDeviceJobsUpdate: copies run one after the other") {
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
  const auto one = rig.newsOf<JobsCopyEnded>();
  REQUIRE(one.size() == 1U);
  CHECK(one[0].copy == 1U);

  rig.accept(second);
  rig.emitSent(second);
  rig.emitText(second, syncOkay());
  const auto both = rig.newsOf<JobsCopyEnded>();
  REQUIRE(both.size() == 2U);
  CHECK(both[1].copy == 2U);
  CHECK(both[1].status == PUSH_STATUS_OK);
}

TEST_CASE("AdbDeviceJobsUpdate: a failed copy lets the next one go") {
  Rig rig;
  const uint32_t first = beginCopy(rig, 1U, memory(bytesOf("one")));
  beginCopy(rig, 2U, memory(bytesOf("two")));
  rig.emitOpened(first);
  rig.emitText(first, refusal("device offline"));
  const auto ended = rig.newsOf<JobsCopyEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].status == PUSH_STATUS_FAILED);
  CHECK(ended[0].message == "device offline");
  CHECK(rig.openedCount() == 2U);
}

TEST_CASE("AdbDeviceJobsUpdate: a piece that reads empty fails the copy") {
  Rig rig;
  const uint32_t channel = beginCopy(rig, 3U, std::make_shared<BrokenSource>());
  rig.accept(channel);

  const auto ended = rig.newsOf<JobsCopyEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].status == PUSH_STATUS_FAILED);
  CHECK(ended[0].message == "the file could not be read to the end");
  CHECK(rig.countOf<io::Close>(channel) == 1U);
}

TEST_CASE("AdbDeviceJobsUpdate: a copy that the device does not answer fails") {
  Rig rig;
  const uint32_t channel = beginCopy(rig, 3U, memory(bytesOf("abc")));
  rig.accept(channel);
  rig.fire(channel + 1U);
  const auto ended = rig.newsOf<JobsCopyEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].status == PUSH_STATUS_FAILED);
  CHECK(ended[0].message == "the device did not answer to the copy");
}

TEST_CASE("AdbDeviceJobsUpdate: a copy that is cut fails with the reason") {
  Rig rig;
  const uint32_t channel = beginCopy(rig, 3U, memory(bytesOf("abc")));
  rig.accept(channel);
  rig.emitClosed(channel, base::Error{base::ERROR_CODE_IO, "reset"});
  const auto ended = rig.newsOf<JobsCopyEnded>();
  REQUIRE(ended.size() == 1U);
  CHECK(ended[0].message == "reset");
}

TEST_CASE(
    "AdbDeviceJobsUpdate: a piece that is read after its copy ended is "
    "dropped") {
  Rig rig;
  rig.hold = true;
  const uint32_t channel = beginCopy(rig, 3U, memory(bytesOf("abc")));
  rig.accept(channel);
  REQUIRE(rig.held.size() == 1U);
  rig << JobsEndClient{CLIENT};
  rig.clear();
  rig.runHeld();
  CHECK(rig.news.empty());
  CHECK(rig.effects.empty());
}

}  // namespace iv::adbdevicejobs
