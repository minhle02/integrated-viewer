#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "iv/devicebar/app/DeviceBarUpdate.h"

namespace iv::devicebar {
namespace {

using Step = mvu::Step<DeviceBarState, DeviceBarCmd>;

// The links of a test app, in its order.
enum TestLink : uint8_t { LINK_SCRCPY = 0, LINK_TERMINAL, LINK_LOGCAT };

DeviceBarState withDevices() {
  DeviceBarState state;
  state.devices = {{"R1", ports::DEVICE_STATUS_READY},
                   {"R2", ports::DEVICE_STATUS_READY},
                   {"R3", ports::DEVICE_STATUS_OFFLINE}};
  return state;
}

LinkSet only(const TestLink i_link) {
  LinkSet set;
  set.set(i_link);
  return set;
}

}  // namespace

TEST_CASE("DeviceBarUpdate: ThemePicked sets the theme, and keeps it") {
  DeviceBarState state = withDevices();
  state.chosen = "R1";
  state.active = only(LINK_LOGCAT);
  CHECK_FALSE(state.theme.has_value());  // follows the system
  const Step step = DeviceBarUpdate::apply(state, ThemePicked{"deep-dark"});
  CHECK(step.state.theme == std::optional<std::string>("deep-dark"));
  CHECK(step.state.chosen == std::optional<std::string>("R1"));
  REQUIRE(step.out.size() == 1U);
  const auto* const keep = std::get_if<KeepTheme>(&step.out.front());
  REQUIRE(keep != nullptr);
  CHECK(keep->name == "deep-dark");
  CHECK(DeviceBarUpdate::apply(step.state, ThemePicked{"stone-light"})
            .state.theme == std::optional<std::string>("stone-light"));
}

TEST_CASE("DeviceBarUpdate: System follows the system again, and keeps none") {
  DeviceBarState state = withDevices();
  state.theme = "deep-dark";
  const Step step = DeviceBarUpdate::apply(state, ThemePicked{});
  CHECK_FALSE(step.state.theme.has_value());
  REQUIRE(step.out.size() == 1U);
  const auto* const keep = std::get_if<KeepTheme>(&step.out.front());
  REQUIRE(keep != nullptr);
  CHECK_FALSE(keep->name.has_value());
}

TEST_CASE("DeviceBarUpdate: a pick with no link active sets the device") {
  const Step step = DeviceBarUpdate::apply(withDevices(), DevicePicked{"R1"});
  CHECK(step.state.chosen == std::optional<std::string>("R1"));
  CHECK_FALSE(step.state.pending.has_value());
  CHECK(step.out.empty());
}

TEST_CASE("DeviceBarUpdate: a device that is not ready is not taken") {
  CHECK_FALSE(DeviceBarUpdate::apply(withDevices(), DevicePicked{"R3"})
                  .state.chosen.has_value());
  CHECK_FALSE(DeviceBarUpdate::apply(withDevices(), DevicePicked{"nope"})
                  .state.chosen.has_value());
}

TEST_CASE(
    "DeviceBarUpdate: a pick while a link is active opens the dialog") {
  DeviceBarState state = withDevices();
  state.chosen = "R1";
  state.active = only(LINK_TERMINAL);
  const Step step = DeviceBarUpdate::apply(state, DevicePicked{"R2"});
  CHECK(step.state.chosen == std::optional<std::string>("R1"));
  CHECK(step.state.pending == std::optional<std::string>("R2"));
  CHECK(step.out.empty());
}

TEST_CASE("DeviceBarUpdate: picking the chosen device again does nothing") {
  DeviceBarState state = withDevices();
  state.chosen = "R1";
  state.active = only(LINK_LOGCAT);
  const Step step = DeviceBarUpdate::apply(state, DevicePicked{"R1"});
  CHECK_FALSE(step.state.pending.has_value());
}

TEST_CASE(
    "DeviceBarUpdate: Yes stops the active links and sets the device") {
  DeviceBarState state = withDevices();
  state.chosen = "R1";
  state.pending = "R2";
  state.active = only(LINK_SCRCPY) | only(LINK_LOGCAT);
  const Step step = DeviceBarUpdate::apply(state, ChangeConfirmed{});
  CHECK(step.state.chosen == std::optional<std::string>("R2"));
  CHECK_FALSE(step.state.pending.has_value());
  REQUIRE(step.out.size() == 1U);
  const auto* const stop = std::get_if<StopLinks>(&step.out[0]);
  REQUIRE(stop != nullptr);
  CHECK(stop->which == state.active);
}

TEST_CASE("DeviceBarUpdate: Yes with nothing pending does nothing") {
  const Step step = DeviceBarUpdate::apply(withDevices(), ChangeConfirmed{});
  CHECK(step.out.empty());
  CHECK_FALSE(step.state.chosen.has_value());
}

TEST_CASE("DeviceBarUpdate: No changes nothing but the dialog") {
  DeviceBarState state = withDevices();
  state.chosen = "R1";
  state.pending = "R2";
  state.active = only(LINK_TERMINAL);
  const Step step = DeviceBarUpdate::apply(state, ChangeCancelled{});
  CHECK(step.state.chosen == std::optional<std::string>("R1"));
  CHECK_FALSE(step.state.pending.has_value());
  CHECK(step.state.active == state.active);
  CHECK(step.out.empty());
}

TEST_CASE(
    "DeviceBarUpdate: the pending device that goes away closes the dialog") {
  DeviceBarState state = withDevices();
  state.chosen = "R1";
  state.pending = "R2";
  state.active = only(LINK_TERMINAL);
  const Step step = DeviceBarUpdate::apply(
      state, DevicesChanged{{{{"R1", ports::DEVICE_STATUS_READY}}, {}}});
  CHECK_FALSE(step.state.pending.has_value());
  CHECK(step.state.chosen == std::optional<std::string>("R1"));
}

TEST_CASE("DeviceBarUpdate: a chosen device that goes away") {
  DeviceBarState state = withDevices();
  state.chosen = "R1";
  const ports::DeviceSnapshot gone{{{"R2", ports::DEVICE_STATUS_READY}}, {}};
  SECTION("with no link active, the bar is empty again") {
    const ports::DeviceSnapshot two{{{"R2", ports::DEVICE_STATUS_READY},
                                     {"R3", ports::DEVICE_STATUS_READY}},
                                    {}};
    CHECK_FALSE(DeviceBarUpdate::apply(state, DevicesChanged{two})
                    .state.chosen.has_value());
  }
  SECTION("with no link active, the only ready device takes its place") {
    CHECK(DeviceBarUpdate::apply(state, DevicesChanged{gone}).state.chosen ==
          std::optional<std::string>("R2"));
  }
  SECTION("with a link active, it stays") {
    state.active = only(LINK_SCRCPY);
    CHECK(DeviceBarUpdate::apply(state, DevicesChanged{gone}).state.chosen ==
          std::optional<std::string>("R1"));
  }
  SECTION("while adb cannot be reached, it stays") {
    ports::DeviceSnapshot lost{{}, base::Error{base::ERROR_CODE_IO, "no adb"}};
    const Step step = DeviceBarUpdate::apply(state, DevicesChanged{lost});
    CHECK(step.state.chosen == std::optional<std::string>("R1"));
    CHECK(step.state.devicesError.has_value());
  }
}

TEST_CASE("DeviceBarUpdate: the only ready device is chosen by itself") {
  DeviceBarState state;
  const auto listed = [&state](ports::DeviceSnapshot i_snapshot) {
    return DeviceBarUpdate::apply(state, DevicesChanged{std::move(i_snapshot)})
        .state;
  };
  SECTION("one ready device, and one that is not ready") {
    CHECK(listed({{{"R1", ports::DEVICE_STATUS_READY},
                   {"R2", ports::DEVICE_STATUS_OFFLINE}},
                  {}})
              .chosen == std::optional<std::string>("R1"));
  }
  SECTION("two ready devices: the user chooses") {
    CHECK_FALSE(listed({{{"R1", ports::DEVICE_STATUS_READY},
                         {"R2", ports::DEVICE_STATUS_READY}},
                        {}})
                    .chosen.has_value());
  }
  SECTION("a second device does not change the choice") {
    state.chosen = "R1";
    CHECK(listed({{{"R1", ports::DEVICE_STATUS_READY},
                   {"R2", ports::DEVICE_STATUS_READY}},
                  {}})
              .chosen == std::optional<std::string>("R1"));
  }
  SECTION("not while adb cannot be reached") {
    CHECK_FALSE(listed({{{"R1", ports::DEVICE_STATUS_READY}},
                        base::Error{base::ERROR_CODE_IO, "no adb"}})
                    .chosen.has_value());
  }
}

TEST_CASE("DeviceBarUpdate: Retry is one command for all the links") {
  const Step step =
      DeviceBarUpdate::apply(withDevices(), DevicesRetryPressed{});
  REQUIRE(step.out.size() == 1U);
  CHECK(std::holds_alternative<RetryDevices>(step.out[0]));
}

TEST_CASE("DeviceBarUpdate: the app tells which links are active") {
  const Step step = DeviceBarUpdate::apply(
      withDevices(), LinksChanged{only(LINK_TERMINAL)});
  CHECK(step.state.active == only(LINK_TERMINAL));
  CHECK_FALSE(DeviceBarUpdate::canChange(step.state));
}

}  // namespace iv::devicebar
