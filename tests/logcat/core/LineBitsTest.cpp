#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>
#include <vector>

#include "iv/logcat/core/LineBits.h"

namespace iv::logcat {
namespace {

TEST_CASE("LineBits makes one word per 64 lines") {
  CHECK(LineBits::create(0U).empty());
  CHECK(LineBits::create(64U).size() == 1U);
  CHECK(LineBits::create(65U).size() == 2U);
}

TEST_CASE("LineBits counts and finds set bits across words") {
  std::vector<uint64_t> bits = LineBits::create(200U);
  const std::vector<uint64_t> lines{0U, 5U, 63U, 64U, 130U, 199U};
  for (const uint64_t line : lines) {
    LineBits::set(bits, line);
  }

  CHECK(LineBits::count(bits) == lines.size());
  uint64_t expectedBefore = 0U;
  for (uint64_t line = 0U; line < 200U; ++line) {
    CAPTURE(line);
    const bool isSet = expectedBefore < lines.size() &&
                       lines[static_cast<size_t>(expectedBefore)] == line;
    CHECK(LineBits::test(bits, line) == isSet);
    CHECK(LineBits::countBefore(bits, line) == expectedBefore);
    expectedBefore += isSet ? 1U : 0U;
  }
  for (size_t index = 0U; index < lines.size(); ++index) {
    CHECK(LineBits::findNth(bits, index) ==
          std::optional<uint64_t>(lines[index]));
  }
  CHECK_FALSE(LineBits::findNth(bits, lines.size()).has_value());
}

TEST_CASE("LineBits has nothing past its end") {
  std::vector<uint64_t> bits = LineBits::create(64U);
  LineBits::set(bits, 63U);

  CHECK_FALSE(LineBits::test(bits, 64U));
  CHECK(LineBits::countBefore(bits, 64U) == 1U);
  CHECK(LineBits::countBefore(bits, 1000U) == 1U);
}

}  // namespace
}  // namespace iv::logcat
