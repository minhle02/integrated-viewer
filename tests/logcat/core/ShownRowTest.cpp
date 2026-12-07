#include <catch2/catch_test_macros.hpp>
#include <string>

#include "iv/logcat/core/LogLineParser.h"
#include "iv/logcat/core/ShownRow.h"

namespace iv::logcat {
namespace {

std::string shown(const std::string_view i_text,
                  ShownParts* o_parts = nullptr) {
  std::string row;
  ShownRow::build(LogLineParser::read(i_text), row, o_parts);
  return row;
}

TEST_CASE("ShownRow: fields are joined by one space, without ':' or padding") {
  CHECK(shown("2026-11-29 00:00:00.001 16320 16329 I WindowManager: msg") ==
        "2026-11-29 00:00:00.001 16320 16329 I WindowManager msg");
  CHECK(shown("11-29 09:21:04.101  1277  1356 D MNLD    : sample message") ==
        "11-29 09:21:04.101 1277 1356 D MNLD sample message");
}

TEST_CASE("ShownRow: a line that is not logcat is its message") {
  CHECK(shown("--------- beginning of crash") ==
        "--------- beginning of crash");
}

TEST_CASE("ShownRow: empty fields are left out") {
  CHECK(shown("11-29 09:21:04.101  1277  1356 D MNLD    :") ==
        "11-29 09:21:04.101 1277 1356 D MNLD");
  CHECK(shown("11-29 09:21:04.101  1277  1356 D : text") ==
        "11-29 09:21:04.101 1277 1356 D text");
}

TEST_CASE("ShownRow: the parts say where each field is") {
  ShownParts parts;
  const std::string row =
      shown("11-29 09:21:04.101  1277  1356 D MNLD    : sample", &parts);
  const auto part = [&row, &parts](const ShownField i_field) {
    const ShownParts::Part one = parts.parts.at(i_field);
    return row.substr(one.offset, one.length);
  };

  CHECK(part(SHOWN_FIELD_TIME) == "11-29 09:21:04.101");
  CHECK(part(SHOWN_FIELD_PID) == "1277");
  CHECK(part(SHOWN_FIELD_TID) == "1356");
  CHECK(part(SHOWN_FIELD_LEVEL) == "D");
  CHECK(part(SHOWN_FIELD_TAG) == "MNLD");
  CHECK(part(SHOWN_FIELD_MESSAGE) == "sample");

  shown("--------- beginning of crash", &parts);
  CHECK(parts.parts.at(SHOWN_FIELD_TIME).length == 0U);
  CHECK(parts.parts.at(SHOWN_FIELD_MESSAGE).length == 28U);
}

}  // namespace
}  // namespace iv::logcat
