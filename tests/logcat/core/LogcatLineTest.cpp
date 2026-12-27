#include <catch2/catch_test_macros.hpp>
#include <string>
#include <string_view>

#include "iv/logcat/core/LogLineParser.h"
#include "iv/logcat/core/LogcatLine.h"

namespace iv::logcat {
namespace {

std::string rebuilt(const std::string_view i_text) {
  std::string line;
  LogcatLine::build(LogLineParser::read(i_text), line);
  return line;
}

TEST_CASE("LogcatLine: lines logcat wrote rebuild byte for byte") {
  // From tests/data/Sample.log and an Android Automotive emulator.
  constexpr std::string_view CRASH =
      "12-06 00:03:18.043  4628  4628 E crash_dump64: failed to get the guest "
      "state header for thread 473: Bad address";
  constexpr std::string_view REASSIGN =
      "12-06 00:03:18.044   645   856 D ConnectivityService: NetReassign [no "
      "changes] [c 0] [a 0] [i 0]";
  constexpr std::string_view LINES[] = {
      "--------- beginning of main",
      "11-29 09:21:04.101  1277  1356 D MNLD    : sample debug message",
      "11-29 09:21:04.103  2040  2040 I wpa_supplicant: sample info message",
      CRASH,
      REASSIGN,
      "12-06 00:03:18.044  4597  4597 I wpa_supplicant: AIDL client version: 3",
      "12-06 00:03:18.044  4597  4597 I wpa     : ",
      "2026-12-06 00:03:18.044  4597  4597 W Tag     :     indented",
  };
  for (const std::string_view text : LINES) {
    CAPTURE(text);
    CHECK(rebuilt(text) == text);
  }
}

TEST_CASE("LogcatLine: spacing is logcat's, whatever the line had") {
  CHECK(rebuilt("11-29 09:21:04.101 1277 1356 D MNLD: sample") ==
        "11-29 09:21:04.101  1277  1356 D MNLD    : sample");
  CHECK(rebuilt("2026-11-29 00:00:00.001 7 8 I Tag: x") ==
        "2026-11-29 00:00:00.001     7     8 I Tag     : x");
}

TEST_CASE("LogcatLine: long ids and tags are not cut") {
  CHECK(rebuilt("11-29 09:21:04.101 123456 1356 I LongTagOfTwelve: m") ==
        "11-29 09:21:04.101 123456  1356 I LongTagOfTwelve: m");
}

TEST_CASE("LogcatLine: a line that is not logcat is its message") {
  CHECK(rebuilt("--------- beginning of main") ==
        "--------- beginning of main");
}

}  // namespace
}  // namespace iv::logcat
