#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <string_view>

#include "iv/logcat/core/LogLineParser.h"

namespace iv::logcat {
namespace {

// Fails the test if i_text does not parse. The views in the result point into
// i_text, so the tests pass string literals, which live forever.
LogLine parseValid(const std::string_view i_text) {
  CAPTURE(i_text);
  const auto result = LogLineParser::parse(i_text);
  REQUIRE(result.has_value());
  // The default is never used: REQUIRE has already stopped an empty result.
  return result.value_or(LogLine{});
}

struct LevelCase {
  std::string_view text;
  LogLevel level;
};

TEST_CASE("LogLineParser parses a line without year") {
  const LogLine line = parseValid(
      "11-29 09:21:04.103  1277  1356 I wpa_supplicant: sample info message");

  CHECK(line.date == "11-29");
  CHECK(line.clockTime == "09:21:04.103");
  CHECK(line.pid == "1277");
  CHECK(line.tid == "1356");
  CHECK(line.level == LOG_LEVEL_INFO);
  CHECK(line.levelText == "I");
  CHECK(line.tag == "wpa_supplicant");
  CHECK(line.message == "sample info message");
}

TEST_CASE("LogLineParser parses a line with year") {
  const LogLine line = parseValid(
      "2026-11-29 09:21:04.103 29884  7734 W CpEventLog(u0): request");

  CHECK(line.date == "2026-11-29");
  CHECK(line.clockTime == "09:21:04.103");
  CHECK(line.pid == "29884");
  CHECK(line.tid == "7734");
  CHECK(line.level == LOG_LEVEL_WARNING);
  CHECK(line.tag == "CpEventLog(u0)");
  CHECK(line.message == "request");
}

TEST_CASE("LogLineParser parses every level") {
  const LevelCase testCase = GENERATE(values<LevelCase>({
      {"11-29 09:21:04.103     1     2 V tag: message", LOG_LEVEL_VERBOSE},
      {"11-29 09:21:04.103     1     2 D tag: message", LOG_LEVEL_DEBUG},
      {"11-29 09:21:04.103     1     2 I tag: message", LOG_LEVEL_INFO},
      {"11-29 09:21:04.103     1     2 W tag: message", LOG_LEVEL_WARNING},
      {"11-29 09:21:04.103     1     2 E tag: message", LOG_LEVEL_ERROR},
      {"11-29 09:21:04.103     1     2 F tag: message", LOG_LEVEL_FATAL},
      {"11-29 09:21:04.103     1     2 S tag: message", LOG_LEVEL_SILENT},
  }));

  CHECK(parseValid(testCase.text).level == testCase.level);
}

TEST_CASE("LogLineParser removes the padding of a tag") {
  const LogLine line =
      parseValid("11-29 09:21:04.103  1277  1356 D MNLD    : sample");

  CHECK(line.tag == "MNLD");
  CHECK(line.message == "sample");
}

TEST_CASE("LogLineParser ends the tag at the first separator") {
  const LogLine line = parseValid(
      "11-29 09:21:04.103  1277  1356 D MNLD: mnld_main_thread: n=2");

  CHECK(line.tag == "MNLD");
  CHECK(line.message == "mnld_main_thread: n=2");
}

TEST_CASE("LogLineParser keeps a colon inside a tag") {
  const LogLine line =
      parseValid("11-29 09:21:04.103  1277  1356 D wifi:scan: started");

  CHECK(line.tag == "wifi:scan");
  CHECK(line.message == "started");
}

TEST_CASE("LogLineParser accepts an empty tag") {
  const LogLine line =
      parseValid("11-29 09:21:04.103  1277  1356 D         : no tag");

  CHECK(line.tag.empty());
  CHECK(line.message == "no tag");
}

TEST_CASE("LogLineParser accepts an empty message") {
  const std::string_view input = GENERATE(
      as<std::string_view>{}, "11-29 09:21:04.103  1277  1356 D MNLD    : ",
      "11-29 09:21:04.103  1277  1356 D MNLD    :");

  const LogLine line = parseValid(input);

  CHECK(line.tag == "MNLD");
  CHECK(line.message.empty());
}

TEST_CASE("LogLineParser ignores a trailing carriage return") {
  const LogLine line =
      parseValid("11-29 09:21:04.103  1277  1356 D MNLD: from Windows\r");

  CHECK(line.message == "from Windows");
}

TEST_CASE("LogLineParser gives the whole line as written, without its end") {
  const std::string_view written =
      "11-29 09:21:04.103  1277  1356 D MNLD    : at the start";

  CHECK(parseValid(written).text == written);
  // With the "\r" of a file written on Windows, and without it.
  const std::string windows = std::string(written) + "\r";
  CHECK(parseValid(windows).text == written);
  // A line with no message still has its text.
  const std::string_view empty = "11-29 09:21:04.103  1277  1356 D MNLD:";
  CHECK(parseValid(empty).text == empty);
}

TEST_CASE("LogLineParser keeps the indentation of a message") {
  const LogLine line = parseValid(
      "11-29 09:21:04.103  1277  1356 E AndroidRuntime: \tat com.foo.Bar");

  CHECK(line.message == "\tat com.foo.Bar");
}

TEST_CASE("LogLineParser rejects a line that is not in threadtime format") {
  const std::string_view input =
      GENERATE(as<std::string_view>{},
               // Not a log line at all
               "", "\r", "not a log line", "--------- beginning of main",
               // Bad or missing date
               "  11-29 09:21:04.103  1277  1356 I tag: message",
               "1-29 09:21:04.103  1277  1356 I tag: message",
               "ab-cd 09:21:04.103  1277  1356 I tag: message",
               "11-299 09:21:04.103  1277  1356 I tag: message",
               // Truncated after each field
               "11-29", "11-29 ", "2026-11-29", "11-29 09:21:04.103",
               "11-29 09:21:04.103  1277", "11-29 09:21:04.103  1277  1356",
               "11-29 09:21:04.103  1277  1356 I",
               "11-29 09:21:04.103  1277  1356 I tag",
               // Bad PID, TID or level
               "11-29 09:21:04.103   abc  1356 I tag: message",
               "11-29 09:21:04.103    -1  1356 I tag: message",
               "11-29 09:21:04.103  1277  13x6 I tag: message",
               "11-29 09:21:04.103  1277  1356 X tag: message",
               "11-29 09:21:04.103  1277  1356 INFO tag: message");

  CAPTURE(input);
  CHECK_FALSE(LogLineParser::parse(input).has_value());
}

TEST_CASE("LogLineParser reads a logcat line as it parses it") {
  constexpr std::string_view TEXT =
      "2026-11-29 09:21:04.103 29884  7734 W CpEventLog(u0): request\r";
  const LogLine line = LogLineParser::read(TEXT);
  const LogLine parsed = parseValid(TEXT);

  CHECK(line.date == parsed.date);
  CHECK(line.clockTime == parsed.clockTime);
  CHECK(line.pid == parsed.pid);
  CHECK(line.level == parsed.level);
  CHECK(line.tag == parsed.tag);
  CHECK(line.message == parsed.message);
  CHECK(line.text == parsed.text);
}

TEST_CASE("LogLineParser reads a line that is not logcat as a message") {
  const std::string_view input = GENERATE(
      as<std::string_view>{}, "--------- beginning of crash", "",
      "    at Foo.bar(Foo.java:1)", "11-29 09:21", "11-29 09:21:04.103  1277");
  CAPTURE(input);

  const LogLine line = LogLineParser::read(input);

  CHECK(line.level == LOG_LEVEL_UNKNOWN);
  CHECK(line.text == input);
  CHECK(line.message == input);
  CHECK(line.date.empty());
  CHECK(line.clockTime.empty());
  CHECK(line.pid.empty());
  CHECK(line.tid.empty());
  CHECK(line.levelText.empty());
  CHECK(line.tag.empty());
}

TEST_CASE("LogLineParser drops a Windows line ending of a line not logcat") {
  const LogLine line = LogLineParser::read("--------- beginning of main\r");

  CHECK(line.text == "--------- beginning of main");
  CHECK(line.message == "--------- beginning of main");
}

}  // namespace
}  // namespace iv::logcat
