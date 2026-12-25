#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "LogPrintUpdate.h"
#include "iv/base/Error.h"
#include "iv/io/Effect.h"
#include "iv/io/Reply.h"
#include "iv/ports/Reactor.h"

namespace iv::cli {
namespace {

using std::chrono::milliseconds;
using Out = LogPrintUpdate::Out;

constexpr milliseconds REPLY{10000};
constexpr ports::ChannelKey KEY{1U, LogPrintUpdate::CHANNEL};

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

// A log print, and what its last step gave.
class Print {
 public:
  Print() : m_state(LogPrintUpdate::initial(io::Reply<LogPrintMsg>(), REPLY)) {}

  Print& operator<<(LogPrintMsg i_msg) {
    auto step = LogPrintUpdate::apply(std::move(m_state), std::move(i_msg));
    m_state = std::move(step.state);
    out = std::move(step.out);
    return *this;
  }

  Print& opened() { return *this << ports::IoEvent(ports::Opened{KEY}); }

  Print& received(const std::string& i_text) {
    return *this << ports::IoEvent(ports::Received{KEY, bytesOf(i_text)});
  }

  Print& closed(std::optional<base::Error> i_error) {
    return *this << ports::IoEvent(
               ports::Closed{KEY, std::move(i_error), std::nullopt});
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

  // The bytes of the log that the last step gave, joined.
  std::string data() const {
    std::string text;
    for (const Out& one : out) {
      if (const auto* const event = std::get_if<LogPrintUpdate::Event>(&one)) {
        if (const auto* const data = std::get_if<LogPrintData>(event)) {
          text += textOf(data->bytes);
        }
      }
    }
    return text;
  }

  // The end that the last step told of, or null.
  const LogPrintEnd* end() const {
    for (const Out& one : out) {
      if (const auto* const event = std::get_if<LogPrintUpdate::Event>(&one)) {
        if (const auto* const found = std::get_if<LogPrintEnd>(event)) {
          return found;
        }
      }
    }
    return nullptr;
  }

  // The message of the end's error, or empty if there is none.
  std::string error() const {
    const LogPrintEnd* const found = end();
    return found != nullptr && found->error ? found->error->message
                                            : std::string{};
  }

  std::vector<Out> out;

 private:
  LogPrintState m_state;
};

TEST_CASE("LogPrintUpdate opens a channel and waits for the server") {
  Print print;

  print << LogPrintStart{"abc"};

  const auto* const open = print.find<io::Open>();
  REQUIRE(open != nullptr);
  CHECK(open->channel == LogPrintUpdate::CHANNEL);
  CHECK(std::holds_alternative<ports::AdbServer>(open->to));
  const auto* const reply = print.find<io::StartTimer>();
  REQUIRE(reply != nullptr);
  CHECK(reply->timer == LogPrintUpdate::REPLY_TIMER);
  CHECK(reply->after == REPLY);
  CHECK(print.end() == nullptr);
}

TEST_CASE("LogPrintUpdate starts only once") {
  Print print;
  print << LogPrintStart{"abc"};

  print << LogPrintStart{"def"};

  CHECK(print.out.empty());
}

TEST_CASE("LogPrintUpdate asks for the device, then for its log") {
  Print print;
  print << LogPrintStart{"abc"};

  print.opened();
  const auto* const transport = print.find<io::Send>();
  REQUIRE(transport != nullptr);
  CHECK(transport->channel == LogPrintUpdate::CHANNEL);
  CHECK(textOf(transport->bytes) == "0012host:transport:abc");

  print.received("OKAY");
  const auto* const logcat = print.find<io::Send>();
  REQUIRE(logcat != nullptr);
  CHECK(textOf(logcat->bytes).ends_with("logcat -v threadtime -T 1"));
  CHECK(print.find<io::CancelTimer>() == nullptr);
  CHECK(print.data().empty());

  print.received("OKAY");
  CHECK(print.find<io::CancelTimer>() != nullptr);
  CHECK(print.end() == nullptr);
}

TEST_CASE("LogPrintUpdate gives the bytes of the log as news") {
  Print print;
  print << LogPrintStart{"abc"};
  print.opened();
  print.received("OKAY");

  print.received("OKAYfirst\nse");
  CHECK(print.data() == "first\nse");
  print.received("cond\n");
  CHECK(print.data() == "cond\n");
  CHECK(print.find<io::Close>() == nullptr);
  CHECK(print.end() == nullptr);
}

TEST_CASE("LogPrintUpdate ends without an error when the log ends") {
  Print print;
  print << LogPrintStart{"abc"};
  print.opened();
  print.received("OKAY");
  print.received("OKAYline\n");

  print.closed(std::nullopt);

  REQUIRE(print.end() != nullptr);
  CHECK_FALSE(print.end()->error.has_value());
  CHECK(print.find<io::Close>() == nullptr);  // the channel is closed already

  // Nothing comes after the end.
  print.received("late\n");
  CHECK(print.out.empty());
}

TEST_CASE("LogPrintUpdate ends with the reason of a lost log") {
  Print print;
  print << LogPrintStart{"abc"};
  print.opened();
  print.received("OKAYOKAY");

  print.closed(base::Error{base::ERROR_CODE_IO, "connection reset"});

  REQUIRE(print.end() != nullptr);
  CHECK(print.error() == "connection reset");
}

TEST_CASE("LogPrintUpdate tells why the server refused the device") {
  Print print;
  print << LogPrintStart{"abc"};
  print.opened();

  print.received("FAIL0016device 'abc' not found");

  REQUIRE(print.end() != nullptr);
  CHECK(print.error() == "device 'abc' not found");
  CHECK(print.find<io::Close>() != nullptr);
  const auto* const cancel = print.find<io::CancelTimer>();
  REQUIRE(cancel != nullptr);
  CHECK(cancel->timer == LogPrintUpdate::REPLY_TIMER);
}

TEST_CASE("LogPrintUpdate tells why a channel could not open") {
  Print print;
  print << LogPrintStart{"abc"};

  print.closed(base::Error{base::ERROR_CODE_IO, "connection refused"});

  REQUIRE(print.end() != nullptr);
  CHECK(print.error() == "connection refused");
}

TEST_CASE("LogPrintUpdate gives up on a server that says nothing") {
  Print print;
  print << LogPrintStart{"abc"};
  print.opened();

  print << io::TimerFired{LogPrintUpdate::REPLY_TIMER};

  CHECK(print.find<io::Close>() != nullptr);
  REQUIRE(print.end() != nullptr);
  CHECK(print.error() == "the adb server did not answer");
}

TEST_CASE("LogPrintUpdate ignores a late timer once the log flows") {
  Print print;
  print << LogPrintStart{"abc"};
  print.opened();
  print.received("OKAYOKAY");

  print << io::TimerFired{LogPrintUpdate::REPLY_TIMER};

  CHECK(print.out.empty());
}

}  // namespace
}  // namespace iv::cli
