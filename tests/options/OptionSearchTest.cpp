#include <catch2/catch_test_macros.hpp>
#include <string>
#include <vector>

#include "iv/options/OptionSearch.h"

namespace iv::options {
namespace {

OptionEntry entry(std::string i_key, std::string i_title,
                  std::string i_description) {
  return {.spec = {.key = std::move(i_key),
                   .title = std::move(i_title),
                   .description = std::move(i_description),
                   .kind = OPTION_KIND_BOOLEAN,
                   .fallback = false,
                   .min = std::nullopt,
                   .max = std::nullopt,
                   .choices = {}},
          .read = {},
          .write = {},
          .reset = {}};
}

std::vector<OptionPart> parts() {
  std::vector<OptionPart> all;
  all.push_back({.id = "appearance",
                 .title = "Appearance",
                 .entries = {entry("theme", "Theme", "The colors.")}});
  all.push_back({.id = "empty", .title = "Empty", .entries = {}});
  all.push_back({.id = "recorder",
                 .title = "Recorder",
                 .entries = {entry("bitrate", "Video bit rate", "Mbit/s."),
                             entry("preRoll", "Seconds before", "Kept."),
                             entry("audio", "Audio", "Records the PRESS.")}});
  return all;
}

TEST_CASE("OptionSearch: no text gives all parts and entries") {
  const std::vector<OptionPart> all = parts();
  const std::vector<PartMatch> found = OptionSearch::find(all, "");
  CHECK(found == std::vector<PartMatch>{{.part = 0U, .entries = {0U}},
                                        {.part = 1U, .entries = {}},
                                        {.part = 2U, .entries = {0U, 1U, 2U}}});
  CHECK(OptionSearch::count(found) == 4U);
}

TEST_CASE("OptionSearch: title, description and key, case ignored") {
  const std::vector<OptionPart> all = parts();
  // "pre" is in the key preRoll and in the description of audio.
  const std::vector<PartMatch> found = OptionSearch::find(all, "PRE");
  CHECK(found == std::vector<PartMatch>{{.part = 2U, .entries = {1U, 2U}}});
  CHECK(OptionSearch::count(found) == 2U);

  CHECK(OptionSearch::find(all, "colors") ==
        std::vector<PartMatch>{{.part = 0U, .entries = {0U}}});
  CHECK(OptionSearch::find(all, "bit rate") ==
        std::vector<PartMatch>{{.part = 2U, .entries = {0U}}});
  CHECK(OptionSearch::find(all, "nothing").empty());
}

}  // namespace
}  // namespace iv::options
