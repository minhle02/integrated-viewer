#include <catch2/catch_test_macros.hpp>
#include <string>
#include <vector>

#include "iv/settingspage/app/SettingsPageUpdate.h"

namespace iv::settingspage {
namespace {

using options::OptionId;
using options::OptionValue;

OptionId bitrate() { return {.part = "recorder", .key = "bitrate"}; }

options::OptionSpec bitrateSpec() {
  return {.key = "bitrate",
          .title = "Video bit rate",
          .description = {},
          .kind = options::OPTION_KIND_INTEGER,
          .fallback = int64_t{8},
          .min = 1.0,
          .max = 40.0,
          .choices = {}};
}

mvu::Step<SettingsPageState, SettingsPageCmd> apply(
    SettingsPageState i_state, const SettingsPageMsg& i_msg) {
  return SettingsPageUpdate::apply(std::move(i_state), i_msg);
}

TEST_CASE("SettingsPageUpdate: the search keeps its text") {
  const auto step = apply({}, SearchEdited{"pre"});
  CHECK(step.state.search == "pre");
  CHECK(step.out.empty());
}

TEST_CASE("SettingsPageUpdate: a good text is written") {
  const auto step = apply(
      {},
      OptionEdited{.option = bitrate(), .spec = bitrateSpec(), .text = "12"});
  CHECK(step.state.refused.empty());
  CHECK(step.out == std::vector<SettingsPageCmd>{
                        WriteOption{.option = bitrate(),
                                    .value = OptionValue{int64_t{12}},
                                    .text = "12"}});
}

TEST_CASE("SettingsPageUpdate: a text that does not fit stays, with why") {
  auto step = apply(
      {},
      OptionEdited{.option = bitrate(), .spec = bitrateSpec(), .text = "99"});
  CHECK(step.out.empty());
  REQUIRE(step.state.refused.contains(bitrate()));
  CHECK(step.state.refused.at(bitrate()) ==
        RefusedText{.text = "99", .reason = "Must be from 1 to 40"});

  // A good text then clears it.
  step = apply(
      std::move(step.state),
      OptionEdited{.option = bitrate(), .spec = bitrateSpec(), .text = "9"});
  CHECK(step.state.refused.empty());
  CHECK(step.out.size() == 1U);
}

TEST_CASE("SettingsPageUpdate: the app can refuse a value") {
  const auto step = apply(
      {}, OptionRefused{
              .option = bitrate(),
              .refused = {.text = "12", .reason = "The section is full"}});
  CHECK(step.state.refused.at(bitrate()).reason == "The section is full");
}

TEST_CASE("SettingsPageUpdate: reset clears a red field and resets") {
  SettingsPageState state;
  state.refused[bitrate()] = {.text = "x", .reason = "Must be a whole number"};
  const auto step = apply(std::move(state), OptionReset{bitrate()});
  CHECK(step.state.refused.empty());
  CHECK(step.out == std::vector<SettingsPageCmd>{ResetOption{bitrate()}});
}

TEST_CASE("SettingsPageUpdate: the switch and reload go to the app") {
  CHECK(apply({}, PluginSwitched{.name = "pointer", .off = true}).out ==
        std::vector<SettingsPageCmd>{
            SwitchPlugin{.name = "pointer", .off = true}});
  SettingsPageState state;
  state.refused[bitrate()] = {.text = "x", .reason = "Must be a whole number"};
  const auto step = apply(std::move(state), PluginsReloaded{});
  CHECK(step.state.refused.empty());
  CHECK(step.out == std::vector<SettingsPageCmd>{ReloadPlugins{}});
}

TEST_CASE("SettingsPageUpdate: Log opens one log, and closes it") {
  auto step = apply({}, LogToggled{"pointer"});
  CHECK(step.state.logOpen == "pointer");
  step = apply(std::move(step.state), LogToggled{"aaos"});
  CHECK(step.state.logOpen == "aaos");
  step = apply(std::move(step.state), LogToggled{"aaos"});
  CHECK_FALSE(step.state.logOpen.has_value());
}

}  // namespace
}  // namespace iv::settingspage
