#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "iv/host/LogWire.h"

namespace iv::host {

TEST_CASE("LogWire: a record goes round", "[host][wire]") {
  const LogRecord record{4U, 1'765'000'000'123U, "[Main.cpp:12][main] started",
                         17U};
  const auto bytes = LogWire::encode(record);
  const auto got = LogWire::decode(bytes);
  REQUIRE(got.has_value());
  CHECK(got->severity == 4U);
  CHECK(got->timeMs == 1'765'000'000'123U);
  CHECK(got->text == record.text);
  CHECK(got->dropped == 17U);
}

TEST_CASE("LogWire: every severity goes round", "[host][wire]") {
  // Fatal to verbose: IV_LOG_LEVEL_FATAL to IV_LOG_LEVEL_VERBOSE.
  for (uint8_t severity = 1U; severity <= 6U; ++severity) {
    const auto got = LogWire::decode(LogWire::encode({severity, 0U, "t", 0U}));
    REQUIRE(got.has_value());
    CHECK(got->severity == severity);
  }
}

TEST_CASE("LogWire: text is not changed", "[host][wire]") {
  const std::string longText(100'000U, 'x');
  for (const std::string& text :
       {std::string{}, std::string("한글 로그"), longText}) {
    const auto got = LogWire::decode(LogWire::encode({3U, 0U, text, 0U}));
    REQUIRE(got.has_value());
    CHECK(got->text == text);
  }
}

TEST_CASE("LogWire: a severity that is not known is an error", "[host][wire]") {
  CHECK_FALSE(LogWire::decode(LogWire::encode({0U, 0U, "t", 0U})).has_value());
  CHECK_FALSE(
      LogWire::decode(LogWire::encode({200U, 0U, "t", 0U})).has_value());
}

TEST_CASE("LogWire: bytes that are not a record are an error", "[host][wire]") {
  const auto bytes = LogWire::encode({3U, 5U, "some text", 0U});
  CHECK_FALSE(LogWire::decode({}).has_value());
  for (size_t length = 0U; length < bytes.size() / 2U; ++length) {
    CHECK_FALSE(LogWire::decode(std::span(bytes).first(length)).has_value());
  }
  const std::vector<std::byte> noise(64U, std::byte{0x5A});
  CHECK_FALSE(LogWire::decode(noise).has_value());
}

}  // namespace iv::host
