// The shell alone, with no loop: the test gives the events of the channels and
// the timers, and looks at what the shell does.

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "iv/adb/ServiceName.h"
#include "iv/adb/ShellPacket.h"
#include "iv/io/Effect.h"
#include "iv/io/Reply.h"
#include "iv/mvu/Overloaded.h"
#include "iv/terminal/session/ShellUpdate.h"

namespace iv::terminal {
namespace {

using Out = ShellUpdate::Out;

constexpr uint64_t TICKET = 7U;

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

// A request to the adb server: its length in hex, then the text.
std::string request(const std::string_view i_text) {
  return std::format("{:04x}{}", i_text.size(), i_text);
}

// An answer with its length in hex.
std::string counted(const std::string_view i_text) {
  return std::format("{:04x}{}", i_text.size(), i_text);
}

std::string packet(const adb::ShellPacketId i_id, const std::string& i_data) {
  return textOf(adb::ShellPacket::encode(i_id, bytesOf(i_data)));
}

ShellTimes times() {
  ShellTimes out;
  out.reply = std::chrono::milliseconds(100);
  out.resizeGap = std::chrono::milliseconds(30);
  out.user = std::chrono::milliseconds(200);
  out.answer = std::chrono::milliseconds(300);
  out.disconnect = std::chrono::milliseconds(20);
  out.back = std::chrono::milliseconds(60);
  return out;
}

// One shell, and what its steps gave since the last clear.
class Rig {
 public:
  Rig() : m_state(ShellUpdate::initial(io::Reply<ShellMsg>(), times())) {}

  Rig& operator<<(ShellMsg i_msg) {
    auto step = ShellUpdate::apply(std::move(m_state), std::move(i_msg));
    m_state = std::move(step.state);
    for (Out& out : step.out) {
      std::visit(
          mvu::Overloaded{
              [this](io::Effect& i_effect) {
                effects.push_back(std::move(i_effect));
              },
              [this](ShellNews& i_news) {
                if (const auto* const piece =
                        std::get_if<ShellOutput>(&i_news)) {
                  output.append(textOf(piece->bytes));
                } else {
                  events.push_back(std::get<ShellEvent>(std::move(i_news)));
                }
              },
          },
          out);
    }
    return *this;
  }

  Rig& opened(const uint32_t i_channel) {
    return *this << ports::IoEvent(ports::Opened{{0U, i_channel}});
  }

  Rig& received(const uint32_t i_channel, const std::string_view i_text) {
    return *this << ports::IoEvent(
               ports::Received{{0U, i_channel}, bytesOf(i_text)});
  }

  Rig& closed(const uint32_t i_channel,
              std::optional<base::Error> i_error = std::nullopt) {
    return *this << ports::IoEvent(ports::Closed{
               {0U, i_channel}, std::move(i_error), std::nullopt});
  }

  Rig& fired(const uint32_t i_timer) {
    return *this << io::TimerFired{i_timer};
  }

  // From the start to an open shell, with what that gave cleared.
  Rig& open() {
    *this << ShellStart{{"R1", 100U, 30U, TICKET}};
    opened(ShellUpdate::CHANNEL_FEATURES);
    received(ShellUpdate::CHANNEL_FEATURES,
             std::string("OKAY") + counted("cmd,shell_v2,abb"));
    opened(ShellUpdate::CHANNEL_SHELL);
    received(ShellUpdate::CHANNEL_SHELL, "OKAY");
    received(ShellUpdate::CHANNEL_SHELL, "OKAY");
    clear();
    return *this;
  }

  void clear() {
    effects.clear();
    events.clear();
    output.clear();
  }

  template <class Kind>
  std::vector<Kind> effectsOf() const {
    std::vector<Kind> found;
    for (const io::Effect& effect : effects) {
      if (const auto* const one = std::get_if<Kind>(&effect)) {
        found.push_back(*one);
      }
    }
    return found;
  }

  // What was sent on i_channel, as text.
  std::string sentOn(const uint32_t i_channel) const {
    std::string text;
    for (const io::Send& send : effectsOf<io::Send>()) {
      if (send.channel == i_channel) {
        text += textOf(send.bytes);
      }
    }
    return text;
  }

  bool opens(const uint32_t i_channel) const {
    for (const io::Open& open : effectsOf<io::Open>()) {
      if (open.channel == i_channel) {
        return true;
      }
    }
    return false;
  }

  bool closes(const uint32_t i_channel) const {
    for (const io::Close& close : effectsOf<io::Close>()) {
      if (close.channel == i_channel) {
        return true;
      }
    }
    return false;
  }

  bool starts(const uint32_t i_timer) const {
    for (const io::StartTimer& start : effectsOf<io::StartTimer>()) {
      if (start.timer == i_timer) {
        return true;
      }
    }
    return false;
  }

  template <class Event>
  std::vector<Event> eventsOf() const {
    std::vector<Event> found;
    for (const ShellEvent& event : events) {
      if (const auto* const one = std::get_if<Event>(&event)) {
        found.push_back(*one);
      }
    }
    return found;
  }

  const ShellState& state() const { return m_state; }

  std::vector<io::Effect> effects;
  std::vector<ShellEvent> events;
  std::string output;

 private:
  ShellState m_state;
};

std::string message(const std::optional<base::Error>& i_error) {
  return i_error.value_or(base::Error{}).message;
}

TEST_CASE("ShellUpdate: a start asks for the features, then for the shell") {
  Rig rig;
  rig << ShellStart{{"R1", 100U, 30U, TICKET}};
  CHECK(rig.opens(ShellUpdate::CHANNEL_FEATURES));
  CHECK(rig.starts(ShellUpdate::TIMER_REPLY));
  rig.opened(ShellUpdate::CHANNEL_FEATURES);
  CHECK(rig.sentOn(ShellUpdate::CHANNEL_FEATURES) ==
        request(adb::ServiceName::features("R1")));

  rig.clear();
  // The list comes in two pieces.
  rig.received(ShellUpdate::CHANNEL_FEATURES, "OKAY000ccmd,");
  CHECK_FALSE(rig.opens(ShellUpdate::CHANNEL_SHELL));
  rig.received(ShellUpdate::CHANNEL_FEATURES, "shell_v2");
  CHECK(rig.closes(ShellUpdate::CHANNEL_FEATURES));
  CHECK(rig.opens(ShellUpdate::CHANNEL_SHELL));

  rig.clear();
  rig.opened(ShellUpdate::CHANNEL_SHELL);
  CHECK(rig.sentOn(ShellUpdate::CHANNEL_SHELL) ==
        request(adb::ServiceName::transport("R1")));
  rig.clear();
  rig.received(ShellUpdate::CHANNEL_SHELL, "OKAY");
  CHECK(rig.sentOn(ShellUpdate::CHANNEL_SHELL) ==
        request(adb::ServiceName::shellPty(ShellUpdate::TERM)));
  CHECK(rig.eventsOf<Started>().empty());

  rig.clear();
  rig.received(ShellUpdate::CHANNEL_SHELL, "OKAY");
  REQUIRE(rig.eventsOf<Started>().size() == 1U);
  CHECK(rig.eventsOf<Started>()[0].ticket == TICKET);
  // Its size first, and then "id -u" beside it.
  CHECK(rig.sentOn(ShellUpdate::CHANNEL_SHELL) ==
        textOf(adb::ShellPacket::windowSize(100U, 30U)));
  CHECK(rig.opens(ShellUpdate::CHANNEL_USER));
  CHECK(rig.starts(ShellUpdate::TIMER_USER));
}

TEST_CASE("ShellUpdate: the output goes out, and an exit ends with its code") {
  Rig rig;
  rig.open();
  rig.received(ShellUpdate::CHANNEL_SHELL,
               packet(adb::SHELL_PACKET_ID_STDOUT, "$ ") +
                   packet(adb::SHELL_PACKET_ID_STDERR, "oops"));
  CHECK(rig.output == "$ oops");
  CHECK(rig.events.empty());

  // A packet cut in two.
  const std::string exit = packet(adb::SHELL_PACKET_ID_EXIT, "\x03");
  rig.received(ShellUpdate::CHANNEL_SHELL, exit.substr(0U, 2U));
  CHECK(rig.events.empty());
  rig.received(ShellUpdate::CHANNEL_SHELL, exit.substr(2U));
  REQUIRE(rig.eventsOf<Ended>().size() == 1U);
  CHECK(rig.eventsOf<Ended>()[0].exitCode == uint8_t{3});
  CHECK_FALSE(rig.eventsOf<Ended>()[0].error.has_value());
  CHECK(rig.closes(ShellUpdate::CHANNEL_SHELL));
  CHECK(rig.state().stage == SHELL_STAGE_IDLE);
}

TEST_CASE("ShellUpdate: root is told from the answer of id -u") {
  const auto userOf = [](const std::string& i_answer) {
    Rig rig;
    rig.open();
    rig.opened(ShellUpdate::CHANNEL_USER);
    CHECK(rig.sentOn(ShellUpdate::CHANNEL_USER) ==
          request(adb::ServiceName::transport("R1")));
    rig.received(ShellUpdate::CHANNEL_USER, "OKAY");
    rig.received(ShellUpdate::CHANNEL_USER, "OKAY" + i_answer);
    rig.closed(ShellUpdate::CHANNEL_USER);
    return rig.eventsOf<UserKnown>();
  };
  const auto root = userOf("0\n");
  REQUIRE(root.size() == 1U);
  CHECK(root[0].isRoot);
  CHECK(root[0].ticket == TICKET);
  const auto shell = userOf("2000\n");
  REQUIRE(shell.size() == 1U);
  CHECK_FALSE(shell[0].isRoot);
  CHECK(userOf("id: unknown\n").empty());
}

TEST_CASE("ShellUpdate: an id -u that takes too long is dropped") {
  Rig rig;
  rig.open();
  rig.fired(ShellUpdate::TIMER_USER);
  CHECK(rig.closes(ShellUpdate::CHANNEL_USER));
  rig.closed(ShellUpdate::CHANNEL_USER);
  CHECK(rig.events.empty());
}

TEST_CASE("ShellUpdate: a device with no shell protocol 2 fails the start") {
  Rig rig;
  rig << ShellStart{{"R1", 100U, 30U, TICKET}};
  rig.opened(ShellUpdate::CHANNEL_FEATURES);
  rig.received(ShellUpdate::CHANNEL_FEATURES, "OKAY" + counted("cmd"));
  REQUIRE(rig.eventsOf<Ended>().size() == 1U);
  CHECK(message(rig.eventsOf<Ended>()[0].error) ==
        "This device has no shell protocol 2 (Android 7 or later)");
  CHECK_FALSE(rig.opens(ShellUpdate::CHANNEL_SHELL));
  CHECK(rig.eventsOf<Started>().empty());
}

TEST_CASE("ShellUpdate: what the adb server refuses fails the start") {
  Rig rig;
  rig << ShellStart{{"R1", 100U, 30U, TICKET}};
  rig.opened(ShellUpdate::CHANNEL_FEATURES);
  rig.received(ShellUpdate::CHANNEL_FEATURES, "FAIL" + counted("no device"));
  REQUIRE(rig.eventsOf<Ended>().size() == 1U);
  CHECK(message(rig.eventsOf<Ended>()[0].error) == "no device");
}

TEST_CASE("ShellUpdate: an adb server that does not answer fails the start") {
  Rig rig;
  rig.open();
  rig << ShellStart{{"R1", 100U, 30U, TICKET + 1U}};
  rig.clear();
  rig.fired(ShellUpdate::TIMER_REPLY);
  REQUIRE(rig.eventsOf<Ended>().size() == 1U);
  CHECK(rig.eventsOf<Ended>()[0].ticket == TICKET + 1U);
  CHECK(message(rig.eventsOf<Ended>()[0].error) ==
        "the adb server did not answer");
  // Once open, the timer is over.
  rig.open();
  rig.fired(ShellUpdate::TIMER_REPLY);
  CHECK(rig.events.empty());
}

TEST_CASE("ShellUpdate: a connection that breaks ends with an error") {
  Rig rig;
  rig.open();
  rig.closed(ShellUpdate::CHANNEL_SHELL);
  REQUIRE(rig.eventsOf<Ended>().size() == 1U);
  CHECK(message(rig.eventsOf<Ended>()[0].error) ==
        "The connection to the device ended");
  CHECK(rig.closes(ShellUpdate::CHANNEL_USER));
}

TEST_CASE("ShellUpdate: a stop ends the shell with no error") {
  Rig rig;
  rig.open();
  rig << ShellStop{};
  REQUIRE(rig.eventsOf<Ended>().size() == 1U);
  CHECK_FALSE(rig.eventsOf<Ended>()[0].error.has_value());
  CHECK_FALSE(rig.eventsOf<Ended>()[0].exitCode.has_value());
  CHECK(rig.closes(ShellUpdate::CHANNEL_SHELL));
  // A stop of no shell does nothing.
  rig.clear();
  rig << ShellStop{};
  CHECK(rig.events.empty());
  CHECK(rig.effects.empty());
}

TEST_CASE("ShellUpdate: a start ends the shell before it") {
  Rig rig;
  rig.open();
  rig << ShellStart{{"R2", 80U, 24U, TICKET + 1U}};
  REQUIRE(rig.eventsOf<Ended>().size() == 1U);
  CHECK(rig.eventsOf<Ended>()[0].ticket == TICKET);
  CHECK_FALSE(rig.eventsOf<Ended>()[0].error.has_value());
  CHECK(rig.closes(ShellUpdate::CHANNEL_SHELL));
  CHECK(rig.opens(ShellUpdate::CHANNEL_FEATURES));
  // The old shell's late bytes are not output.
  rig.received(ShellUpdate::CHANNEL_SHELL,
               packet(adb::SHELL_PACKET_ID_STDOUT, "late"));
  CHECK(rig.output.empty());
}

TEST_CASE("ShellUpdate: keys wait for the shell to open, then go at once") {
  Rig rig;
  rig << ShellWrite{"ignored"};  // no shell
  CHECK(rig.effects.empty());
  rig << ShellStart{{"R1", 100U, 30U, TICKET}};
  rig << ShellWrite{"ls"} << ShellWrite{"\r"};
  rig.opened(ShellUpdate::CHANNEL_FEATURES);
  rig.received(ShellUpdate::CHANNEL_FEATURES, "OKAY" + counted("shell_v2"));
  rig.opened(ShellUpdate::CHANNEL_SHELL);
  rig.received(ShellUpdate::CHANNEL_SHELL, "OKAY");
  rig.clear();
  rig.received(ShellUpdate::CHANNEL_SHELL, "OKAY");
  CHECK(rig.sentOn(ShellUpdate::CHANNEL_SHELL) ==
        textOf(adb::ShellPacket::windowSize(100U, 30U)) +
            packet(adb::SHELL_PACKET_ID_STDIN, "ls\r"));

  rig.clear();
  rig << ShellWrite{"x"};
  CHECK(rig.sentOn(ShellUpdate::CHANNEL_SHELL) ==
        packet(adb::SHELL_PACKET_ID_STDIN, "x"));
}

TEST_CASE("ShellUpdate: sizes go at most once a gap, the last one last") {
  Rig rig;
  rig.open();  // its first size started the gap
  rig << ShellResize{90U, 20U} << ShellResize{91U, 21U};
  CHECK(rig.sentOn(ShellUpdate::CHANNEL_SHELL).empty());
  rig.fired(ShellUpdate::TIMER_RESIZE);
  CHECK(rig.sentOn(ShellUpdate::CHANNEL_SHELL) ==
        textOf(adb::ShellPacket::windowSize(91U, 21U)));
  CHECK(rig.starts(ShellUpdate::TIMER_RESIZE));

  // After a quiet gap, a size goes at once.
  rig.fired(ShellUpdate::TIMER_RESIZE);
  rig.clear();
  rig << ShellResize{92U, 22U};
  CHECK(rig.sentOn(ShellUpdate::CHANNEL_SHELL) ==
        textOf(adb::ShellPacket::windowSize(92U, 22U)));
}

TEST_CASE("ShellUpdate: a size before the shell opens is its first") {
  Rig rig;
  rig << ShellStart{{"R1", 100U, 30U, TICKET}};
  rig << ShellResize{120U, 40U};
  rig.opened(ShellUpdate::CHANNEL_FEATURES);
  rig.received(ShellUpdate::CHANNEL_FEATURES, "OKAY" + counted("shell_v2"));
  rig.opened(ShellUpdate::CHANNEL_SHELL);
  rig.received(ShellUpdate::CHANNEL_SHELL, "OKAY");
  rig.clear();
  rig.received(ShellUpdate::CHANNEL_SHELL, "OKAY");
  CHECK(rig.sentOn(ShellUpdate::CHANNEL_SHELL) ==
        textOf(adb::ShellPacket::windowSize(120U, 40U)));
}

TEST_CASE("ShellUpdate: a full feed stops the reads until it has room") {
  Rig rig;
  rig.open();
  rig << ShellFeedFull{};
  CHECK(rig.effectsOf<io::PauseRead>().size() == 1U);
  rig << ShellFeedFull{};
  CHECK(rig.effectsOf<io::PauseRead>().size() == 1U);
  rig << ShellFeedRoom{};
  CHECK(rig.effectsOf<io::ResumeRead>().size() == 1U);

  // A feed that is full when the next shell opens holds it back at once.
  rig << ShellFeedFull{};
  rig.open();
  rig << ShellStop{};
  rig << ShellFeedFull{};
  rig.clear();
  rig << ShellStart{{"R1", 100U, 30U, TICKET}};
  rig.opened(ShellUpdate::CHANNEL_FEATURES);
  rig.received(ShellUpdate::CHANNEL_FEATURES, "OKAY" + counted("shell_v2"));
  rig.opened(ShellUpdate::CHANNEL_SHELL);
  rig.received(ShellUpdate::CHANNEL_SHELL, "OKAY");
  rig.received(ShellUpdate::CHANNEL_SHELL, "OKAY");
  CHECK(rig.effectsOf<io::PauseRead>().size() == 1U);
}

// A restart of the daemon, up to its answer.
void ask(Rig& o_rig, const ports::AdbdUser i_user, const uint64_t i_ticket) {
  o_rig << ShellRestartAdbd{"R1", i_user, i_ticket};
  o_rig.opened(ShellUpdate::CHANNEL_ADBD);
  o_rig.received(ShellUpdate::CHANNEL_ADBD, "OKAY");
  o_rig.received(ShellUpdate::CHANNEL_ADBD, "OKAY");
}

TEST_CASE("ShellUpdate: a restart waits for the device to go and come back") {
  Rig rig;
  rig << ShellRestartAdbd{"R1", ports::ADBD_USER_ROOT, 9U};
  CHECK(rig.opens(ShellUpdate::CHANNEL_ADBD));
  rig.opened(ShellUpdate::CHANNEL_ADBD);
  rig.received(ShellUpdate::CHANNEL_ADBD, "OKAY");
  CHECK(rig.sentOn(ShellUpdate::CHANNEL_ADBD) ==
        request(adb::ServiceName::transport("R1")) +
            request(adb::ServiceName::root()));
  rig.received(ShellUpdate::CHANNEL_ADBD, "OKAYrestarting adbd ");
  rig.received(ShellUpdate::CHANNEL_ADBD, "as root\n");
  rig.clear();
  rig.closed(ShellUpdate::CHANNEL_ADBD);
  REQUIRE(rig.eventsOf<AdbdAnswer>().size() == 1U);
  CHECK(rig.eventsOf<AdbdAnswer>()[0].text == "restarting adbd as root");
  CHECK(rig.eventsOf<AdbdAnswer>()[0].restarting);
  CHECK(rig.eventsOf<AdbdAnswer>()[0].ticket == 9U);

  // The device goes.
  CHECK(rig.opens(ShellUpdate::CHANNEL_WAIT));
  rig.opened(ShellUpdate::CHANNEL_WAIT);
  CHECK(rig.sentOn(ShellUpdate::CHANNEL_WAIT) ==
        request(adb::ServiceName::waitForDisconnect("R1")));
  rig.received(ShellUpdate::CHANNEL_WAIT, "OKAY");
  rig.clear();
  rig.received(ShellUpdate::CHANNEL_WAIT, "OKAY");
  // It comes back.
  CHECK(rig.closes(ShellUpdate::CHANNEL_WAIT));
  CHECK(rig.opens(ShellUpdate::CHANNEL_WAIT));
  rig.opened(ShellUpdate::CHANNEL_WAIT);
  CHECK(rig.sentOn(ShellUpdate::CHANNEL_WAIT) ==
        request(adb::ServiceName::waitForDevice("R1")));
  CHECK(rig.eventsOf<AdbdBack>().empty());
  rig.received(ShellUpdate::CHANNEL_WAIT, "OKAYOKAY");
  REQUIRE(rig.eventsOf<AdbdBack>().size() == 1U);
  CHECK_FALSE(rig.eventsOf<AdbdBack>()[0].error.has_value());
  CHECK(rig.state().adbd == ADBD_PHASE_IDLE);
}

TEST_CASE("ShellUpdate: unroot asks for unroot") {
  Rig rig;
  rig << ShellRestartAdbd{"R1", ports::ADBD_USER_SHELL, 9U};
  rig.opened(ShellUpdate::CHANNEL_ADBD);
  rig.received(ShellUpdate::CHANNEL_ADBD, "OKAY");
  CHECK(rig.sentOn(ShellUpdate::CHANNEL_ADBD)
            .ends_with(request(adb::ServiceName::unroot())));
}

TEST_CASE("ShellUpdate: an answer that is not a restart ends it there") {
  Rig rig;
  ask(rig, ports::ADBD_USER_ROOT, 9U);
  rig.received(ShellUpdate::CHANNEL_ADBD, "adbd is already running as root\n");
  rig.closed(ShellUpdate::CHANNEL_ADBD);
  REQUIRE(rig.eventsOf<AdbdAnswer>().size() == 1U);
  CHECK_FALSE(rig.eventsOf<AdbdAnswer>()[0].restarting);
  CHECK(rig.eventsOf<AdbdBack>().empty());
  CHECK_FALSE(rig.opens(ShellUpdate::CHANNEL_WAIT));
  CHECK(rig.state().adbd == ADBD_PHASE_IDLE);
}

TEST_CASE("ShellUpdate: a restart that the server refuses is reported") {
  Rig rig;
  rig << ShellRestartAdbd{"R1", ports::ADBD_USER_ROOT, 9U};
  rig.opened(ShellUpdate::CHANNEL_ADBD);
  rig.received(ShellUpdate::CHANNEL_ADBD, "FAIL" + counted("device offline"));
  REQUIRE(rig.eventsOf<AdbdBack>().size() == 1U);
  CHECK(message(rig.eventsOf<AdbdBack>()[0].error) == "device offline");
  CHECK(rig.eventsOf<AdbdAnswer>().empty());
}

TEST_CASE("ShellUpdate: a device that does not come back is reported") {
  Rig rig;
  ask(rig, ports::ADBD_USER_ROOT, 9U);
  rig.received(ShellUpdate::CHANNEL_ADBD, "restarting adbd as root\n");
  rig.closed(ShellUpdate::CHANNEL_ADBD);
  rig.opened(ShellUpdate::CHANNEL_WAIT);
  rig.received(ShellUpdate::CHANNEL_WAIT, "OKAYOKAY");
  REQUIRE(rig.state().adbd == ADBD_PHASE_COMING);
  rig.clear();
  rig.fired(ShellUpdate::TIMER_ADBD);
  REQUIRE(rig.eventsOf<AdbdBack>().size() == 1U);
  CHECK(message(rig.eventsOf<AdbdBack>()[0].error) ==
        "The device did not come back after the restart");
  CHECK(rig.closes(ShellUpdate::CHANNEL_WAIT));
}

TEST_CASE("ShellUpdate: a daemon that did not go away is waited for at once") {
  Rig rig;
  ask(rig, ports::ADBD_USER_ROOT, 9U);
  rig.received(ShellUpdate::CHANNEL_ADBD, "restarting adbd as root\n");
  rig.closed(ShellUpdate::CHANNEL_ADBD);
  rig.clear();
  rig.fired(ShellUpdate::TIMER_ADBD);  // the device did not go
  CHECK(rig.closes(ShellUpdate::CHANNEL_WAIT));
  rig.opened(ShellUpdate::CHANNEL_WAIT);
  CHECK(rig.sentOn(ShellUpdate::CHANNEL_WAIT) ==
        request(adb::ServiceName::waitForDevice("R1")));
  rig.received(ShellUpdate::CHANNEL_WAIT, "OKAYOKAY");
  REQUIRE(rig.eventsOf<AdbdBack>().size() == 1U);
  CHECK_FALSE(rig.eventsOf<AdbdBack>()[0].error.has_value());
}

TEST_CASE("ShellUpdate: restarts run one after the other") {
  Rig rig;
  ask(rig, ports::ADBD_USER_ROOT, 1U);
  rig << ShellRestartAdbd{"R1", ports::ADBD_USER_SHELL, 2U};
  rig.clear();
  rig.received(ShellUpdate::CHANNEL_ADBD, "adbd is already running as root");
  rig.closed(ShellUpdate::CHANNEL_ADBD);
  REQUIRE(rig.eventsOf<AdbdAnswer>().size() == 1U);
  CHECK(rig.eventsOf<AdbdAnswer>()[0].ticket == 1U);
  // The second asks now.
  CHECK(rig.opens(ShellUpdate::CHANNEL_ADBD));
  rig.clear();
  rig.opened(ShellUpdate::CHANNEL_ADBD);
  rig.received(ShellUpdate::CHANNEL_ADBD, "OKAY");
  CHECK(rig.sentOn(ShellUpdate::CHANNEL_ADBD)
            .ends_with(request(adb::ServiceName::unroot())));
}

}  // namespace
}  // namespace iv::terminal
