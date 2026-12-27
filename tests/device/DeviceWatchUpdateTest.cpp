#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/device/DeviceWatchUpdate.h"
#include "iv/io/Effect.h"
#include "iv/io/Reply.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/Reactor.h"

namespace iv::device {
namespace {

using std::chrono::milliseconds;
using Out = DeviceWatchUpdate::Out;

constexpr AdbTimes TIMES{milliseconds(10), milliseconds(40), milliseconds(1000),
                         milliseconds(3000)};
constexpr ports::ChannelKey KEY{1U, DeviceWatchUpdate::CHANNEL};
constexpr ports::ChannelKey START_KEY{1U, DeviceWatchUpdate::START_CHANNEL};

// A process of the program with the words, and the other fields as new.
ports::Process processOf(std::filesystem::path i_program,
                         std::vector<std::string> i_words) {
  ports::Process process;
  process.program = std::move(i_program);
  process.words = std::move(i_words);
  return process;
}

ports::Process adbStart() { return processOf("/sdk/adb", {"start-server"}); }

std::vector<std::byte> bytesOf(const std::string& i_text) {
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

// A watch, and what its last step gave.
class Watch {
 public:
  explicit Watch(std::optional<ports::Process> i_starter)
      : m_state(DeviceWatchUpdate::initial(io::Reply<DeviceWatchMsg>(), TIMES,
                                           std::move(i_starter))) {}

  Watch& operator<<(DeviceWatchMsg i_msg) {
    auto step = DeviceWatchUpdate::apply(std::move(m_state), std::move(i_msg));
    m_state = std::move(step.state);
    out = std::move(step.out);
    return *this;
  }

  Watch& received(const std::string& i_text) {
    return *this << ports::IoEvent(ports::Received{KEY, bytesOf(i_text)});
  }

  Watch& closed(std::optional<base::Error> i_error) {
    return *this << ports::IoEvent(
               ports::Closed{KEY, std::move(i_error), std::nullopt});
  }

  // The process that starts the server says something, or ends.
  Watch& startSaid(const std::string& i_text) {
    return *this << ports::IoEvent(ports::Received{START_KEY, bytesOf(i_text)});
  }
  Watch& startEnded(std::optional<int32_t> i_code,
                    std::optional<base::Error> i_error = std::nullopt) {
    return *this << ports::IoEvent(
               ports::Closed{START_KEY, std::move(i_error), i_code});
  }

  // The open of the start's process in the last step, or null.
  const io::Open* startOpen() const {
    for (const Out& one : out) {
      if (const auto* const effect = std::get_if<io::Effect>(&one)) {
        const auto* const open = std::get_if<io::Open>(effect);
        if (open != nullptr &&
            open->channel == DeviceWatchUpdate::START_CHANNEL) {
          return open;
        }
      }
    }
    return nullptr;
  }

  template <class Effect>
  const Effect* find() const {
    for (const Out& one : out) {
      if (const auto* const effect = std::get_if<io::Effect>(&one)) {
        if (const auto* const found = std::get_if<Effect>(effect)) {
          return found;
        }
      }
    }
    return nullptr;
  }

  // The news of the last step.
  std::vector<ports::DeviceSnapshot> news() const {
    std::vector<ports::DeviceSnapshot> found;
    for (const Out& one : out) {
      if (const auto* const snapshot =
              std::get_if<ports::DeviceSnapshot>(&one)) {
        found.push_back(*snapshot);
      }
    }
    return found;
  }

  // The message of the last step's news, or empty.
  std::string error() const {
    const auto snapshots = news();
    if (snapshots.size() != 1U) {
      return {};
    }
    const std::optional<base::Error>& error = snapshots[0].error;
    return error ? error->message : std::string{};
  }

  // The pause that the last step started, or none.
  std::optional<milliseconds> pause() const {
    const auto* const timer = find<io::StartTimer>();
    if (timer == nullptr || timer->timer != DeviceWatchUpdate::PAUSE_TIMER) {
      return std::nullopt;
    }
    return std::chrono::duration_cast<milliseconds>(timer->after);
  }

  const DeviceWatchState& state() const { return m_state; }

  std::vector<Out> out;

 private:
  DeviceWatchState m_state;
};

base::Error refused() {
  return base::Error{base::ERROR_CODE_IO, "connection refused"};
}

TEST_CASE(
    "DeviceWatchUpdate asks for the lists when the first listener comes") {
  Watch watch(std::nullopt);

  watch << WatchDevices{};
  REQUIRE(watch.find<io::Open>() != nullptr);
  const auto* const reply = watch.find<io::StartTimer>();
  REQUIRE(reply != nullptr);
  CHECK(reply->timer == DeviceWatchUpdate::REPLY_TIMER);

  watch << ports::IoEvent(ports::Opened{KEY});
  const auto* const request = watch.find<io::Send>();
  REQUIRE(request != nullptr);
  CHECK(textOf(request->bytes) == "0012host:track-devices");

  watch.received("OKAY0022a\tdevice\nb\toffline\nc\tunauthorized\n");
  CHECK(watch.find<io::CancelTimer>() != nullptr);
  const auto news = watch.news();
  REQUIRE(news.size() == 1U);
  REQUIRE(news[0].devices.size() == 3U);
  CHECK(news[0].devices[0].serial == "a");
  CHECK(news[0].devices[0].status == ports::DEVICE_STATUS_READY);
  CHECK(news[0].devices[1].status == ports::DEVICE_STATUS_OFFLINE);
  CHECK(news[0].devices[2].status == ports::DEVICE_STATUS_UNAUTHORIZED);
  CHECK_FALSE(news[0].error.has_value());

  // A list in pieces comes once it is whole.
  watch.received("000");
  CHECK(watch.news().empty());
  watch.received("0");
  REQUIRE(watch.news().size() == 1U);
  CHECK(watch.news()[0].devices.empty());

  // A second listener does not start a second watch.
  watch << WatchDevices{};
  CHECK(watch.out.empty());
}

TEST_CASE("DeviceWatchUpdate starts a server that cannot be reached, once") {
  Watch watch(adbStart());
  watch << WatchDevices{};

  watch.closed(refused());
  const auto* const start = watch.startOpen();
  REQUIRE(start != nullptr);
  const auto* const process = std::get_if<ports::Process>(&start->to);
  REQUIRE(process != nullptr);
  CHECK(process->program == "/sdk/adb");
  CHECK(process->words == std::vector<std::string>{"start-server"});
  const auto* const limit = watch.find<io::StartTimer>();
  REQUIRE(limit != nullptr);
  CHECK(limit->timer == DeviceWatchUpdate::START_TIMER);
  CHECK(limit->after == TIMES.serverStart);
  CHECK(watch.news().empty());

  watch.startSaid("* daemon started successfully\n");
  CHECK(watch.out.empty());
  watch.startEnded(0);
  const auto* const cancel = watch.find<io::CancelTimer>();
  REQUIRE(cancel != nullptr);
  CHECK(cancel->timer == DeviceWatchUpdate::START_TIMER);
  const auto* const open = watch.find<io::Open>();
  REQUIRE(open != nullptr);
  CHECK(open->channel == DeviceWatchUpdate::CHANNEL);

  // Still not reached: no second start.
  watch.closed(refused());
  CHECK(watch.startOpen() == nullptr);
  CHECK(watch.error() == "connection refused");
  CHECK(watch.pause() == TIMES.firstPause);
}

TEST_CASE("DeviceWatchUpdate tells what a failed start of the server said") {
  Watch watch(adbStart());
  watch << WatchDevices{};
  watch.closed(refused());
  REQUIRE(watch.startOpen() != nullptr);

  watch.startSaid("error: could not install *smartsocket* listener\n");
  watch.startEnded(1);
  CHECK(watch.error() ==
        "cannot start the adb server: adb start-server failed (exit 1): "
        "error: could not install *smartsocket* listener");
  CHECK(watch.pause() == TIMES.firstPause);
}

TEST_CASE("DeviceWatchUpdate tells why the server's program cannot run") {
  Watch watch(adbStart());
  watch << WatchDevices{};
  watch.closed(refused());

  watch.startEnded(std::nullopt,
                   base::Error{base::ERROR_CODE_IO, "/sdk/adb: not found"});
  CHECK(watch.error() == "cannot start the adb server: /sdk/adb: not found");
}

TEST_CASE("DeviceWatchUpdate ends a start of the server that takes too long") {
  Watch watch(adbStart());
  watch << WatchDevices{};
  watch.closed(refused());

  watch << io::TimerFired{DeviceWatchUpdate::START_TIMER};
  const auto* const close = watch.find<io::Close>();
  REQUIRE(close != nullptr);
  CHECK(close->channel == DeviceWatchUpdate::START_CHANNEL);
  CHECK(watch.error() ==
        "cannot start the adb server: adb start-server did not finish");
  REQUIRE(watch.pause().has_value());

  // An end that comes after it changes nothing.
  watch.startEnded(0);
  CHECK(watch.out.empty());
}

TEST_CASE("DeviceWatchUpdate waits longer after each failure, up to a limit") {
  Watch watch(std::nullopt);
  watch << WatchDevices{};

  std::vector<milliseconds> pauses;
  for (uint32_t index = 0U; index < 4U; ++index) {
    watch.closed(refused());
    const std::optional<milliseconds> pause = watch.pause();
    REQUIRE(pause.has_value());
    pauses.push_back(pause.value_or(milliseconds(0)));
    watch << io::TimerFired{DeviceWatchUpdate::PAUSE_TIMER};
    REQUIRE(watch.find<io::Open>() != nullptr);
  }

  CHECK(pauses == std::vector<milliseconds>{milliseconds(10), milliseconds(20),
                                            milliseconds(40),
                                            milliseconds(40)});
}

TEST_CASE("DeviceWatchUpdate starts the server again only when asked") {
  Watch watch(adbStart());
  watch << WatchDevices{};
  watch.closed(refused());
  REQUIRE(watch.startOpen() != nullptr);
  watch.startEnded(1);
  CHECK(watch.error() ==
        "cannot start the adb server: adb start-server failed (exit 1)");
  REQUIRE(watch.pause().has_value());

  // The next try only connects.
  watch << io::TimerFired{DeviceWatchUpdate::PAUSE_TIMER};
  watch.closed(refused());
  CHECK(watch.startOpen() == nullptr);
  CHECK(watch.error() == "connection refused");

  // The user asks: the pause ends now, and the server may start.
  watch << RetryDevices{};
  const auto* const cancel = watch.find<io::CancelTimer>();
  REQUIRE(cancel != nullptr);
  CHECK(cancel->timer == DeviceWatchUpdate::PAUSE_TIMER);
  REQUIRE(watch.find<io::Open>() != nullptr);
  watch.closed(refused());
  CHECK(watch.startOpen() != nullptr);
}

TEST_CASE("DeviceWatchUpdate tries at once after a failure the user retried") {
  Watch watch(std::nullopt);
  watch << WatchDevices{};
  watch << RetryDevices{};

  watch.closed(refused());

  CHECK(watch.error() == "connection refused");
  CHECK_FALSE(watch.pause().has_value());
  CHECK(watch.find<io::Open>() != nullptr);
}

TEST_CASE("DeviceWatchUpdate gives up on a server that says nothing") {
  Watch watch(adbStart());
  watch << WatchDevices{};
  watch << ports::IoEvent(ports::Opened{KEY});

  watch << io::TimerFired{DeviceWatchUpdate::REPLY_TIMER};

  CHECK(watch.find<io::Close>() != nullptr);
  // The server runs: nothing to start.
  CHECK(watch.startOpen() == nullptr);
  CHECK(watch.error() == "the adb server did not answer");
  CHECK(watch.pause().has_value());
}

TEST_CASE("DeviceWatchUpdate tells why the server refused") {
  Watch watch(std::nullopt);
  watch << WatchDevices{};
  watch << ports::IoEvent(ports::Opened{KEY});

  watch.received("FAIL0004nope");

  CHECK(watch.find<io::Close>() != nullptr);
  CHECK(watch.error() == "nope");
}

TEST_CASE("DeviceWatchUpdate reports a lost server and comes back soon") {
  Watch watch(std::nullopt);
  watch << WatchDevices{};
  watch.closed(refused());
  watch << io::TimerFired{DeviceWatchUpdate::PAUSE_TIMER};
  watch.closed(refused());
  CHECK(watch.pause() == milliseconds(20));
  watch << io::TimerFired{DeviceWatchUpdate::PAUSE_TIMER};
  watch << ports::IoEvent(ports::Opened{KEY});
  watch.received("OKAY0009a\tdevice\n");
  REQUIRE(watch.news().size() == 1U);

  watch.closed(std::nullopt);

  CHECK(watch.find<io::Close>() == nullptr);  // it is closed already
  CHECK(watch.error() == "the adb server closed the connection");
  // A connection that gave a list starts the pauses again.
  CHECK(watch.pause() == TIMES.firstPause);
}

TEST_CASE("DeviceWatchUpdate ignores the events of a connection that ended") {
  Watch watch(std::nullopt);
  watch << WatchDevices{};
  watch.closed(refused());
  REQUIRE(watch.state().phase == DEVICE_WATCH_PHASE_PAUSED);

  watch.received("OKAY0009a\tdevice\n");
  CHECK(watch.out.empty());
  watch << io::TimerFired{DeviceWatchUpdate::REPLY_TIMER};
  CHECK(watch.out.empty());
  watch.startEnded(0);
  CHECK(watch.out.empty());
}

}  // namespace
}  // namespace iv::device
