// The words of the command line of iv_integrated_desktop.

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "IntegratedOptions.h"

namespace iv::integrated {

TEST_CASE("IntegratedOptions: no words is the plain window") {
  const auto parsed = OptionsParser::parse({});
  REQUIRE(parsed.has_value());
  const Options options = parsed.value_or(Options{});
  CHECK_FALSE(options.title.has_value());
  CHECK_FALSE(options.fork.has_value());
  CHECK_FALSE(options.screenshot.has_value());
  CHECK(options.page == PAGE_INTEGRATED);
  CHECK(options.layout == LAYOUT_MIRROR_TERMINAL_LOGCAT);
}

TEST_CASE("IntegratedOptions: --layout takes the key of each layout") {
  const std::array<std::pair<std::string, Layout>, LAYOUT_MAX> keys{{
      {"mirror-terminal-logcat", LAYOUT_MIRROR_TERMINAL_LOGCAT},
      {"two-mirrors-terminal", LAYOUT_TWO_MIRRORS_TERMINAL},
      {"two-mirrors", LAYOUT_TWO_MIRRORS},
      {"two-mirrors-logcat", LAYOUT_TWO_MIRRORS_LOGCAT},
  }};
  for (const auto& [key, layout] : keys) {
    CAPTURE(key);
    const auto parsed =
        OptionsParser::parse({"--screenshot", "out.png", "--layout", key});
    REQUIRE(parsed.has_value());
    CHECK(parsed.value_or(Options{}).layout == layout);
  }
  CHECK_FALSE(OptionsParser::parse({"--layout", "three-mirrors"}).has_value());
  CHECK_FALSE(OptionsParser::parse({"--layout"}).has_value());
}

TEST_CASE("IntegratedOptions: --title goes with the other options") {
  const auto parsed = OptionsParser::parse(
      {"--adb", "/bin/adb", "--title", "AAOS-48213", "--fork", "ticket"});
  REQUIRE(parsed.has_value());
  const Options options = parsed.value_or(Options{});
  CHECK(options.title == std::optional<std::string>("AAOS-48213"));
  CHECK(options.adb == std::optional<std::filesystem::path>("/bin/adb"));
  CHECK(options.fork == std::optional<std::string>("ticket"));
  const auto parsedPicture =
      OptionsParser::parse({"--screenshot", "out.png", "dark", "--title", "T 1",
                            "--page", "logcat"});
  REQUIRE(parsedPicture.has_value());
  const Options picture = parsedPicture.value_or(Options{});
  CHECK(picture.title == std::optional<std::string>("T 1"));
  CHECK(picture.theme.has_value());
  CHECK(picture.page == PAGE_LOGCAT);
}

TEST_CASE("IntegratedOptions: words that make no sense give nothing") {
  CHECK_FALSE(OptionsParser::parse({"--title"}).has_value());
  CHECK_FALSE(OptionsParser::parse({"--page", "other"}).has_value());
  CHECK_FALSE(OptionsParser::parse({"file.log"}).has_value());
  CHECK_FALSE(OptionsParser::parse({"--screenshot", "out.png", "no-such-theme"})
                  .has_value());
}

}  // namespace iv::integrated
