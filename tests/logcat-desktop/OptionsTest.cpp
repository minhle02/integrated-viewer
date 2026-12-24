// The words of the command line of iv_logcat_desktop.

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "Options.h"

namespace iv::desktop {
namespace {

std::optional<Options> parse(const std::vector<const char*>& i_words) {
  return OptionsParser::parse(i_words);
}

}  // namespace

TEST_CASE("Options: --fork gives the ticket of another window") {
  const auto options = parse({"--fork", "v=1&serial=R1&capture=logcat-1.log"});
  REQUIRE(options.has_value());
  CHECK(options->fork ==
        std::optional<std::string>("v=1&serial=R1&capture=logcat-1.log"));
  CHECK(options->files.empty());
}

TEST_CASE("Options: --fork goes with --adb, in either order") {
  const auto first = parse({"--adb", "/bin/adb", "--fork", "ticket"});
  REQUIRE(first.has_value());
  CHECK(first->adb == std::optional<std::filesystem::path>("/bin/adb"));
  CHECK(first->fork == std::optional<std::string>("ticket"));
  const auto second = parse({"--fork", "ticket", "--adb", "/bin/adb"});
  REQUIRE(second.has_value());
  CHECK(second->adb == std::optional<std::filesystem::path>("/bin/adb"));
  CHECK(second->fork == std::optional<std::string>("ticket"));
}

TEST_CASE("Options: --fork with no ticket makes no sense") {
  CHECK_FALSE(parse({"--fork"}).has_value());
}

TEST_CASE("Options: without --fork, a window is not a fork") {
  const auto options = parse({"a.log"});
  REQUIRE(options.has_value());
  CHECK_FALSE(options->fork.has_value());
  REQUIRE(options->files.size() == 1U);
}

}  // namespace iv::desktop
