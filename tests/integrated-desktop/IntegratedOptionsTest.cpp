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
  CHECK_FALSE(OptionsParser::parse({"--no-such-option", "a"}).has_value());
  CHECK_FALSE(OptionsParser::parse({"--screenshot"}).has_value());
  // The set-up of a picture needs a picture first.
  CHECK_FALSE(OptionsParser::parse({"--quick", "text"}).has_value());
  CHECK_FALSE(OptionsParser::parse({"--screenshot", "out.png", "--search"})
                  .has_value());
}

TEST_CASE("IntegratedOptions: other words are files to open") {
  const auto parsed =
      OptionsParser::parse({"--title", "AAOS-48213", "a.log", "b.log"});
  REQUIRE(parsed.has_value());
  const Options options = parsed.value_or(Options{});
  CHECK(options.title == std::optional<std::string>("AAOS-48213"));
  CHECK(options.files == std::vector<std::filesystem::path>{"a.log", "b.log"});
  CHECK_FALSE(options.screenshot.has_value());
  CHECK_FALSE(options.fork.has_value());
}

TEST_CASE("IntegratedOptions: before --screenshot, a set-up word is a file") {
  const auto parsed = OptionsParser::parse({"select", "dark"});
  REQUIRE(parsed.has_value());
  const Options options = parsed.value_or(Options{});
  CHECK(options.files == std::vector<std::filesystem::path>{"select", "dark"});
  CHECK_FALSE(options.select);
  CHECK_FALSE(options.theme.has_value());
}

TEST_CASE("IntegratedOptions: after --screenshot, words set up the log") {
  const auto parsed = OptionsParser::parse({"--screenshot",
                                            "out.png",
                                            "light",
                                            "select",
                                            "bookmark",
                                            "filter",
                                            "order",
                                            "stream",
                                            "pause",
                                            "--quick",
                                            "q",
                                            "--search",
                                            "s",
                                            "--color-tag",
                                            "C",
                                            "--hide-tag",
                                            "H",
                                            "--from",
                                            "14:05",
                                            "--to",
                                            "15",
                                            "--lines",
                                            "4",
                                            "a.log"});
  REQUIRE(parsed.has_value());
  const Options options = parsed.value_or(Options{});
  CHECK(options.screenshot == std::optional<std::filesystem::path>("out.png"));
  CHECK(options.theme.has_value());
  CHECK(options.select);
  CHECK(options.bookmark);
  CHECK(options.filterDialog);
  CHECK(options.order);
  CHECK(options.stream);
  CHECK(options.pause);
  CHECK(options.quickMessage == std::optional<std::string>("q"));
  CHECK(options.search == std::optional<std::string>("s"));
  CHECK(options.colorTag == std::optional<std::string>("C"));
  CHECK(options.hideTag == std::optional<std::string>("H"));
  CHECK(options.from == std::optional<std::string>("14:05"));
  CHECK(options.to == std::optional<std::string>("15"));
  CHECK(options.lines == std::optional<uint32_t>(4U));
  CHECK(options.files == std::vector<std::filesystem::path>{"a.log"});
  for (const char* const lines : {"0", "11", "4x", ""}) {
    CHECK_FALSE(
        OptionsParser::parse({"--screenshot", "out.png", "--lines", lines}));
  }
}

TEST_CASE("IntegratedOptions: a theme name may come later in a picture") {
  const auto parsed =
      OptionsParser::parse({"--screenshot", "out.png", "select", "dark"});
  REQUIRE(parsed.has_value());
  const Options options = parsed.value_or(Options{});
  CHECK(options.select);
  CHECK(options.theme.has_value());
  CHECK(options.files.empty());
}

}  // namespace iv::integrated
