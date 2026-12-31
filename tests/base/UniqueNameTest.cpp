#include <catch2/catch_test_macros.hpp>
#include <optional>
#include <string>
#include <vector>

#include "iv/base/UniqueName.h"

namespace iv::base {
namespace {

TEST_CASE("UniqueName: names are the same with no case for English letters") {
  CHECK(UniqueName::same("Car boot", "CAR BOOT"));
  CHECK_FALSE(UniqueName::same("Car", "Cars"));
  CHECK_FALSE(UniqueName::same("\xc3\x89", "\xc3\xa9"));  // É and é
}

TEST_CASE("UniqueName: a name is cut to 64 characters, not bytes") {
  CHECK(UniqueName::tidy("  noise \n") == "noise");
  CHECK(UniqueName::tidy(std::string(80U, 'a')).size() == 64U);
  std::string wide;
  for (int32_t at = 0; at < 70; ++at) {
    wide += "\xc3\xa9";
  }
  CHECK(UniqueName::tidy(wide).size() == 128U);
}

TEST_CASE("UniqueName: a taken name gets a number") {
  const std::vector<std::string> taken = {"Noise", "noise (2)"};
  CHECK(UniqueName::free("Car", taken) == "Car");
  CHECK(UniqueName::free("NOISE", taken) == "NOISE (3)");
  const std::vector<std::string> full = {std::string(64U, 'a')};
  CHECK(UniqueName::free(std::string(64U, 'a'), full) ==
        std::string(60U, 'a') + " (2)");
}

TEST_CASE("UniqueName: equal names pair in their order") {
  const std::vector<std::string> have = {"car", "logs", "Car"};
  const std::vector<std::string> wanted = {"CAR", "car", "car", "new"};
  CHECK(UniqueName::pairs(have, wanted) ==
        std::vector<std::optional<size_t>>{0U, 2U, std::nullopt, std::nullopt});
}

}  // namespace
}  // namespace iv::base
