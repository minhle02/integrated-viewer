#include <catch2/catch_test_macros.hpp>
#include <string>
#include <vector>

#include "iv/options/OptionCatalog.h"

namespace iv::options {
namespace {

// An entry that keeps its value in a variable of the test.
OptionEntry entryOver(OptionValue& o_value, std::vector<std::string>& o_calls) {
  return {.spec = {.key = "bitrate",
                   .title = "Video bit rate",
                   .description = {},
                   .kind = OPTION_KIND_INTEGER,
                   .fallback = int64_t{8},
                   .min = 1.0,
                   .max = 40.0,
                   .choices = {}},
          .read = [&o_value] { return o_value; },
          .write = [&o_value, &o_calls](const OptionValue& i_value)
              -> std::expected<void, std::string> {
            o_calls.emplace_back("write");
            o_value = i_value;
            return {};
          },
          .reset =
              [&o_value, &o_calls] {
                o_calls.emplace_back("reset");
                o_value = int64_t{8};
              }};
}

TEST_CASE("OptionCatalog: write checks the value, then keeps it") {
  OptionValue value = int64_t{8};
  std::vector<std::string> calls;
  OptionCatalog catalog;
  std::vector<OptionPart> parts;
  parts.push_back({.id = "recorder",
                   .title = "Recorder",
                   .entries = {entryOver(value, calls)}});
  catalog.setParts(std::move(parts));

  CHECK(catalog.write({"recorder", "bitrate"}, int64_t{12}));
  CHECK(value == OptionValue{int64_t{12}});
  CHECK(OptionCatalog::changed(*catalog.find({"recorder", "bitrate"})));

  CHECK(catalog.write({"recorder", "bitrate"}, int64_t{99}).error() ==
        "Must be from 1 to 40");
  CHECK(value == OptionValue{int64_t{12}});

  CHECK(catalog.write({"recorder", "other"}, int64_t{1}).error() ==
        "No such option");
  CHECK(catalog.write({"other", "bitrate"}, int64_t{1}).error() ==
        "No such option");
  CHECK(calls == std::vector<std::string>{"write"});
}

TEST_CASE("OptionCatalog: reset goes back to the default") {
  OptionValue value = int64_t{20};
  std::vector<std::string> calls;
  OptionCatalog catalog;
  std::vector<OptionPart> parts;
  parts.push_back({.id = "recorder",
                   .title = "Recorder",
                   .entries = {entryOver(value, calls)}});
  catalog.setParts(std::move(parts));

  catalog.reset({"recorder", "bitrate"});
  catalog.reset({"recorder", "other"});
  CHECK(value == OptionValue{int64_t{8}});
  CHECK_FALSE(OptionCatalog::changed(*catalog.find({"recorder", "bitrate"})));
  CHECK(calls == std::vector<std::string>{"reset"});
}

TEST_CASE("OptionCatalog: a write that the entry refuses gives its reason") {
  OptionValue value = int64_t{8};
  std::vector<std::string> calls;
  OptionEntry entry = entryOver(value, calls);
  entry.write = [](const OptionValue&) -> std::expected<void, std::string> {
    return std::unexpected("The section is full");
  };
  OptionCatalog catalog;
  std::vector<OptionPart> parts;
  parts.push_back(
      {.id = "recorder", .title = "Recorder", .entries = {std::move(entry)}});
  catalog.setParts(std::move(parts));
  CHECK(catalog.write({"recorder", "bitrate"}, int64_t{12}).error() ==
        "The section is full");
}

}  // namespace
}  // namespace iv::options
