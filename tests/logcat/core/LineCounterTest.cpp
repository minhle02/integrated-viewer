#include <catch2/catch_test_macros.hpp>
#include <span>
#include <string_view>

#include "iv/logcat/core/LineCounter.h"

namespace iv::logcat {
namespace {

void feed(LineCounter& o_counter, const std::string_view i_text) {
  o_counter.feed(std::as_bytes(std::span(i_text)));
}

TEST_CASE("LineCounter counts nothing for empty input") {
  LineCounter counter;
  feed(counter, "");
  REQUIRE(counter.lineCount() == 0U);
}

TEST_CASE("LineCounter counts a final line without a newline") {
  LineCounter counter;
  feed(counter, "one\ntwo");
  REQUIRE(counter.lineCount() == 2U);
}

TEST_CASE("LineCounter joins a line split across chunks") {
  LineCounter counter;
  feed(counter, "one\ntw");
  feed(counter, "");
  feed(counter, "o\n");
  REQUIRE(counter.lineCount() == 2U);
}

}  // namespace
}  // namespace iv::logcat
