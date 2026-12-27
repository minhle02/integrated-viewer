#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <limits>
#include <string>

#include "iv/options/OptionRules.h"

namespace iv::options {
namespace {

OptionSpec integerSpec() {
  return {.key = "bitrate",
          .title = "Video bit rate",
          .description = {},
          .kind = OPTION_KIND_INTEGER,
          .fallback = int64_t{8},
          .min = 1.0,
          .max = 40.0,
          .choices = {}};
}

OptionSpec numberSpec() {
  return {.key = "scale",
          .title = "Scale",
          .description = {},
          .kind = OPTION_KIND_NUMBER,
          .fallback = 1.0,
          .min = 0.5,
          .max = std::nullopt,
          .choices = {}};
}

OptionSpec choiceSpec() {
  return {.key = "output",
          .title = "Output",
          .description = {},
          .kind = OPTION_KIND_CHOICE,
          .fallback = std::string("commands"),
          .min = std::nullopt,
          .max = std::nullopt,
          .choices = {{.value = "commands", .label = "Commands only"},
                      {.value = "all", .label = "Whole output"}}};
}

OptionSpec spec(const OptionKind i_kind, OptionValue i_fallback) {
  return {.key = "key",
          .title = "Title",
          .description = {},
          .kind = i_kind,
          .fallback = std::move(i_fallback),
          .min = std::nullopt,
          .max = std::nullopt,
          .choices = {}};
}

TEST_CASE("OptionRules: a key is letters, digits, '_' and '-'") {
  CHECK(OptionRules::isKey("bitrate"));
  CHECK(OptionRules::isKey("Max_rate-2"));
  CHECK_FALSE(OptionRules::isKey(""));
  CHECK_FALSE(OptionRules::isKey("a b"));
  CHECK_FALSE(OptionRules::isKey("a.b"));
  CHECK_FALSE(OptionRules::isKey("version"));
  CHECK(OptionRules::isKey(std::string(OptionRules::MOST_KEY_BYTES, 'a')));
  CHECK_FALSE(
      OptionRules::isKey(std::string(OptionRules::MOST_KEY_BYTES + 1U, 'a')));
}

TEST_CASE("OptionRules: good specs pass") {
  CHECK(OptionRules::checkSpec(integerSpec()));
  CHECK(OptionRules::checkSpec(numberSpec()));
  CHECK(OptionRules::checkSpec(choiceSpec()));
  CHECK(OptionRules::checkSpec(spec(OPTION_KIND_BOOLEAN, true)));
  CHECK(OptionRules::checkSpec(spec(OPTION_KIND_STRING, std::string("x"))));
}

TEST_CASE("OptionRules: a spec that breaks a rule gives the reason") {
  OptionSpec badKey = integerSpec();
  badKey.key = "a.b";
  CHECK(OptionRules::checkSpec(badKey).error().starts_with("the key \"a.b\""));

  OptionSpec noTitle = integerSpec();
  noTitle.title.clear();
  CHECK(OptionRules::checkSpec(noTitle).error() == "an option needs a title");

  OptionSpec rangeOnText = spec(OPTION_KIND_STRING, std::string());
  rangeOnText.max = 3.0;
  CHECK(OptionRules::checkSpec(rangeOnText).error() ==
        "min and max are only for an integer or a number");

  OptionSpec upsideDown = integerSpec();
  upsideDown.min = 50.0;
  CHECK(OptionRules::checkSpec(upsideDown).error() ==
        "min must not be over max");

  OptionSpec noChoices = choiceSpec();
  noChoices.choices.clear();
  CHECK(OptionRules::checkSpec(noChoices).error() == "a choice needs choices");

  OptionSpec twice = choiceSpec();
  twice.choices.push_back({.value = "all", .label = "Again"});
  CHECK(OptionRules::checkSpec(twice).error() ==
        "the choice \"all\" is there twice");

  OptionSpec choicesOnText = spec(OPTION_KIND_STRING, std::string());
  choicesOnText.choices = {{.value = "a", .label = "a"}};
  CHECK(OptionRules::checkSpec(choicesOnText).error() ==
        "choices are only for a choice");

  OptionSpec outside = integerSpec();
  outside.fallback = int64_t{41};
  CHECK(OptionRules::checkSpec(outside).error() ==
        "the default does not fit: Must be from 1 to 40");

  OptionSpec wrongType = integerSpec();
  wrongType.fallback = std::string("8");
  CHECK(OptionRules::checkSpec(wrongType).error() ==
        "the default does not fit: Must be a whole number");
}

TEST_CASE("OptionRules: check takes values in the range") {
  const OptionSpec bitrate = integerSpec();
  CHECK(OptionRules::check(bitrate, int64_t{1}) == OptionValue{int64_t{1}});
  CHECK(OptionRules::check(bitrate, int64_t{40}) == OptionValue{int64_t{40}});
  CHECK(OptionRules::check(bitrate, int64_t{0}).error() ==
        "Must be from 1 to 40");
  CHECK(OptionRules::check(bitrate, 8.0).error() == "Must be a whole number");

  OptionSpec atLeast = integerSpec();
  atLeast.max.reset();
  CHECK(OptionRules::check(atLeast, int64_t{0}).error() ==
        "Must be at least 1");
  OptionSpec atMost = integerSpec();
  atMost.min.reset();
  CHECK(OptionRules::check(atMost, int64_t{41}).error() ==
        "Must be at most 40");
}

TEST_CASE("OptionRules: a number takes an integer as a double") {
  const OptionSpec scale = numberSpec();
  CHECK(OptionRules::check(scale, int64_t{2}) == OptionValue{2.0});
  CHECK(OptionRules::check(scale, 0.75) == OptionValue{0.75});
  CHECK(OptionRules::check(scale, 0.25).error() == "Must be at least 0.5");
  CHECK_FALSE(OptionRules::check(scale, std::nan("")));
  CHECK_FALSE(
      OptionRules::check(scale, std::numeric_limits<double>::infinity()));
  CHECK_FALSE(OptionRules::check(scale, true));
}

TEST_CASE("OptionRules: strings, booleans and choices") {
  const OptionSpec text = spec(OPTION_KIND_STRING, std::string());
  CHECK(OptionRules::check(text,
                           std::string(OptionRules::MOST_STRING_BYTES, 'x')));
  CHECK(OptionRules::check(
            text, std::string(OptionRules::MOST_STRING_BYTES + 1U, 'x'))
            .error() == "Must be at most 1024 bytes");
  CHECK_FALSE(OptionRules::check(text, int64_t{1}));

  const OptionSpec flag = spec(OPTION_KIND_BOOLEAN, false);
  CHECK(OptionRules::check(flag, true) == OptionValue{true});
  CHECK_FALSE(OptionRules::check(flag, int64_t{1}));

  const OptionSpec output = choiceSpec();
  CHECK(OptionRules::check(output, std::string("all")));
  CHECK(OptionRules::check(output, std::string("Whole output")).error() ==
        "Must be one of the choices");
}

TEST_CASE("OptionRules: parse reads the text of a field") {
  CHECK(OptionRules::parse(integerSpec(), " 12 ") == OptionValue{int64_t{12}});
  CHECK(OptionRules::parse(integerSpec(), "12.5").error() ==
        "Must be a whole number");
  CHECK(OptionRules::parse(integerSpec(), "").error() ==
        "Must be a whole number");
  CHECK(OptionRules::parse(integerSpec(), "99999999999999999999").error() ==
        "Too large");
  CHECK(OptionRules::parse(integerSpec(), "41").error() ==
        "Must be from 1 to 40");

  CHECK(OptionRules::parse(numberSpec(), "1.5") == OptionValue{1.5});
  CHECK(OptionRules::parse(numberSpec(), "2") == OptionValue{2.0});
  CHECK(OptionRules::parse(numberSpec(), "abc").error() == "Must be a number");
  CHECK(OptionRules::parse(numberSpec(), "nan").error() == "Must be a number");

  const OptionSpec flag = spec(OPTION_KIND_BOOLEAN, false);
  CHECK(OptionRules::parse(flag, "true") == OptionValue{true});
  CHECK(OptionRules::parse(flag, "false") == OptionValue{false});
  CHECK_FALSE(OptionRules::parse(flag, "yes"));

  CHECK(OptionRules::parse(spec(OPTION_KIND_STRING, std::string()), " a ") ==
        OptionValue{std::string(" a ")});
  CHECK(OptionRules::parse(choiceSpec(), "all") ==
        OptionValue{std::string("all")});
  CHECK_FALSE(OptionRules::parse(choiceSpec(), "none"));
}

TEST_CASE("OptionRules: text gives what parse takes back") {
  CHECK(OptionRules::text(true) == "true");
  CHECK(OptionRules::text(int64_t{-3}) == "-3");
  CHECK(OptionRules::text(0.5) == "0.5");
  CHECK(OptionRules::text(2.0) == "2");
  CHECK(OptionRules::text(std::string("x y")) == "x y");
  CHECK(OptionRules::parse(numberSpec(), OptionRules::text(0.7)) ==
        OptionValue{0.7});
}

TEST_CASE("OptionRules: a choice shows its label") {
  CHECK(OptionRules::label(choiceSpec(), "all") == "Whole output");
  CHECK(OptionRules::label(choiceSpec(), "gone") == "gone");
}

}  // namespace
}  // namespace iv::options
