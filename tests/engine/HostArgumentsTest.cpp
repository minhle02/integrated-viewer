#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

#include "HostArguments.h"
#include "iv/base/Log.h"

namespace iv::engine {
namespace {

std::expected<HostOptions, std::string> parse(
    std::vector<std::string> i_words) {
  return HostArguments::parse(i_words);
}

}  // namespace

TEST_CASE("HostArguments: nothing given is the defaults",
          "[engine][arguments]") {
  const auto options = parse({});
  REQUIRE(options.has_value());
  CHECK_FALSE(options->cacheFolder.has_value());
  CHECK(options->threads == 4U);
  CHECK_FALSE(options->openTimeout.has_value());
  CHECK(options->logLevel == IV_LOG_LEVEL_WARNING);
  CHECK_FALSE(options->openPaths);
  CHECK_FALSE(options->streams);
  CHECK_FALSE(options->captureFolder.has_value());
  CHECK_FALSE(options->help);
}

TEST_CASE("HostArguments: each option", "[engine][arguments]") {
  const auto options =
      parse({"--cache-folder", "/var/caches", "--threads", "8",
             "--open-timeout", "90", "--log-level", "debug", "--open-paths"});
  REQUIRE(options.has_value());
  CHECK(options->cacheFolder == std::filesystem::path("/var/caches"));
  CHECK(options->threads == 8U);
  CHECK(options->openTimeout == std::chrono::seconds(90));
  CHECK(options->logLevel == IV_LOG_LEVEL_DEBUG);
  CHECK(options->openPaths);
  CHECK(parse({"--help"}).value_or(HostOptions{}).help);
}

TEST_CASE("HostArguments: every level has its name", "[engine][arguments]") {
  CHECK(parse({"--log-level", "fatal"})->logLevel == IV_LOG_LEVEL_FATAL);
  CHECK(parse({"--log-level", "error"})->logLevel == IV_LOG_LEVEL_ERROR);
  CHECK(parse({"--log-level", "warning"})->logLevel == IV_LOG_LEVEL_WARNING);
  CHECK(parse({"--log-level", "info"})->logLevel == IV_LOG_LEVEL_INFO);
  CHECK(parse({"--log-level", "debug"})->logLevel == IV_LOG_LEVEL_DEBUG);
  CHECK(parse({"--log-level", "verbose"})->logLevel == IV_LOG_LEVEL_VERBOSE);
}

TEST_CASE("HostArguments: what is not right is refused, and says why",
          "[engine][arguments]") {
  CHECK_FALSE(parse({"--nothing"}).has_value());
  CHECK_FALSE(parse({"file.log"}).has_value());
  CHECK_FALSE(parse({"--threads"}).has_value());  // no value
  CHECK_FALSE(parse({"--threads", "0"}).has_value());
  CHECK_FALSE(parse({"--threads", "257"}).has_value());
  CHECK_FALSE(parse({"--threads", "4x"}).has_value());
  CHECK_FALSE(parse({"--threads", "-1"}).has_value());
  CHECK_FALSE(parse({"--open-timeout", "0"}).has_value());
  CHECK_FALSE(parse({"--open-timeout", "soon"}).has_value());
  CHECK_FALSE(parse({"--log-level", "loud"}).has_value());
  CHECK_FALSE(parse({"--cache-folder", ""}).has_value());
  CHECK_FALSE(parse({"--open-paths", "--open-paths"}).has_value());
  CHECK_FALSE(parse({"--threads", "2", "--threads", "3"}).has_value());
  // A value is the next word, even if it looks like an option.
  CHECK_FALSE(parse({"--cache-folder", "--open-paths"}).value().openPaths);
  CHECK(parse({"--threads", "0"}).error().contains("--threads"));
}

TEST_CASE("HostArguments: streams need a folder to write to, and no other does",
          "[engine][arguments]") {
  const auto streams = parse({"--streams", "--capture-folder", "/captures"});
  REQUIRE(streams.has_value());
  CHECK(streams->streams);
  CHECK(streams->captureFolder == std::filesystem::path("/captures"));

  CHECK_FALSE(parse({"--streams"}).has_value());
  CHECK_FALSE(parse({"--capture-folder", "/captures"}).has_value());
  CHECK_FALSE(parse({"--streams", "--capture-folder"}).has_value());
  CHECK_FALSE(parse({"--streams", "--capture-folder", ""}).has_value());
  CHECK_FALSE(
      parse({"--streams", "--streams", "--capture-folder", "/c"}).has_value());
  // Help is asked for alone, and needs no more.
  CHECK(parse({"--help", "--streams"})->help);
}

}  // namespace iv::engine
