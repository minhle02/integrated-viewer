#include <catch2/catch_test_macros.hpp>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "iv/integrated/app/IntegratedUpdate.h"

namespace iv::integrated {
namespace {

using Step = mvu::Step<IntegratedState, IntegratedCmd>;

IntegratedState withDevices() {
  IntegratedState state;
  state.devices = {{"R1", ports::DEVICE_STATUS_READY},
                   {"R2", ports::DEVICE_STATUS_READY},
                   {"R3", ports::DEVICE_STATUS_OFFLINE}};
  return state;
}

WidgetSet only(const Widget i_widget) {
  WidgetSet set;
  set.set(i_widget);
  return set;
}

}  // namespace

TEST_CASE("IntegratedUpdate: PagePicked sets the page, and nothing else") {
  IntegratedState state = withDevices();
  state.chosen = "R1";
  state.active = only(WIDGET_LOGCAT);
  const Step step = IntegratedUpdate::apply(state, PagePicked{PAGE_LOGCAT});
  CHECK(step.state.page == PAGE_LOGCAT);
  CHECK(step.state.chosen == std::optional<std::string>("R1"));
  CHECK(step.out.empty());
  CHECK(IntegratedUpdate::apply(step.state, PagePicked{PAGE_INTEGRATED})
            .state.page == PAGE_INTEGRATED);
  CHECK(IntegratedUpdate::apply(step.state, PagePicked{PAGE_MAX}).state.page ==
        PAGE_LOGCAT);
}

TEST_CASE("IntegratedUpdate: ThemePicked sets the theme, and keeps it") {
  IntegratedState state = withDevices();
  state.chosen = "R1";
  state.active = only(WIDGET_LOGCAT);
  CHECK_FALSE(state.theme.has_value());  // follows the system
  const Step step = IntegratedUpdate::apply(state, ThemePicked{"deep-dark"});
  CHECK(step.state.theme == std::optional<std::string>("deep-dark"));
  CHECK(step.state.chosen == std::optional<std::string>("R1"));
  CHECK(step.state.page == PAGE_INTEGRATED);
  REQUIRE(step.out.size() == 1U);
  const auto* const keep = std::get_if<KeepTheme>(&step.out.front());
  REQUIRE(keep != nullptr);
  CHECK(keep->name == "deep-dark");
  CHECK(IntegratedUpdate::apply(step.state, ThemePicked{"stone-light"})
            .state.theme == std::optional<std::string>("stone-light"));
}

TEST_CASE("IntegratedUpdate: System follows the system again, and keeps none") {
  IntegratedState state = withDevices();
  state.theme = "deep-dark";
  const Step step = IntegratedUpdate::apply(state, ThemePicked{});
  CHECK_FALSE(step.state.theme.has_value());
  REQUIRE(step.out.size() == 1U);
  const auto* const keep = std::get_if<KeepTheme>(&step.out.front());
  REQUIRE(keep != nullptr);
  CHECK_FALSE(keep->name.has_value());
}

TEST_CASE("IntegratedUpdate: a pick with no widget active sets the device") {
  const Step step = IntegratedUpdate::apply(withDevices(), DevicePicked{"R1"});
  CHECK(step.state.chosen == std::optional<std::string>("R1"));
  CHECK_FALSE(step.state.pending.has_value());
  CHECK(step.out.empty());
}

TEST_CASE("IntegratedUpdate: a device that is not ready is not taken") {
  CHECK_FALSE(IntegratedUpdate::apply(withDevices(), DevicePicked{"R3"})
                  .state.chosen.has_value());
  CHECK_FALSE(IntegratedUpdate::apply(withDevices(), DevicePicked{"nope"})
                  .state.chosen.has_value());
}

TEST_CASE(
    "IntegratedUpdate: a pick while a widget is active opens the dialog") {
  IntegratedState state = withDevices();
  state.chosen = "R1";
  state.active = only(WIDGET_TERMINAL);
  const Step step = IntegratedUpdate::apply(state, DevicePicked{"R2"});
  CHECK(step.state.chosen == std::optional<std::string>("R1"));
  CHECK(step.state.pending == std::optional<std::string>("R2"));
  CHECK(step.out.empty());
}

TEST_CASE("IntegratedUpdate: picking the chosen device again does nothing") {
  IntegratedState state = withDevices();
  state.chosen = "R1";
  state.active = only(WIDGET_LOGCAT);
  const Step step = IntegratedUpdate::apply(state, DevicePicked{"R1"});
  CHECK_FALSE(step.state.pending.has_value());
}

TEST_CASE(
    "IntegratedUpdate: Yes stops the active widgets and sets the device") {
  IntegratedState state = withDevices();
  state.chosen = "R1";
  state.pending = "R2";
  state.active = only(WIDGET_SCRCPY) | only(WIDGET_LOGCAT);
  const Step step = IntegratedUpdate::apply(state, ChangeConfirmed{});
  CHECK(step.state.chosen == std::optional<std::string>("R2"));
  CHECK_FALSE(step.state.pending.has_value());
  REQUIRE(step.out.size() == 1U);
  const auto* const stop = std::get_if<StopWidgets>(&step.out[0]);
  REQUIRE(stop != nullptr);
  CHECK(stop->which == state.active);
}

TEST_CASE("IntegratedUpdate: Yes with nothing pending does nothing") {
  const Step step = IntegratedUpdate::apply(withDevices(), ChangeConfirmed{});
  CHECK(step.out.empty());
  CHECK_FALSE(step.state.chosen.has_value());
}

TEST_CASE("IntegratedUpdate: No changes nothing but the dialog") {
  IntegratedState state = withDevices();
  state.chosen = "R1";
  state.pending = "R2";
  state.active = only(WIDGET_TERMINAL);
  const Step step = IntegratedUpdate::apply(state, ChangeCancelled{});
  CHECK(step.state.chosen == std::optional<std::string>("R1"));
  CHECK_FALSE(step.state.pending.has_value());
  CHECK(step.state.active == state.active);
  CHECK(step.out.empty());
}

TEST_CASE(
    "IntegratedUpdate: the pending device that goes away closes the dialog") {
  IntegratedState state = withDevices();
  state.chosen = "R1";
  state.pending = "R2";
  state.active = only(WIDGET_TERMINAL);
  const Step step = IntegratedUpdate::apply(
      state, DevicesChanged{{{{"R1", ports::DEVICE_STATUS_READY}}, {}}});
  CHECK_FALSE(step.state.pending.has_value());
  CHECK(step.state.chosen == std::optional<std::string>("R1"));
}

TEST_CASE("IntegratedUpdate: a chosen device that goes away") {
  IntegratedState state = withDevices();
  state.chosen = "R1";
  const ports::DeviceSnapshot gone{{{"R2", ports::DEVICE_STATUS_READY}}, {}};
  SECTION("with no widget active, the bar is empty again") {
    const ports::DeviceSnapshot two{{{"R2", ports::DEVICE_STATUS_READY},
                                     {"R3", ports::DEVICE_STATUS_READY}},
                                    {}};
    CHECK_FALSE(IntegratedUpdate::apply(state, DevicesChanged{two})
                    .state.chosen.has_value());
  }
  SECTION("with no widget active, the only ready device takes its place") {
    CHECK(IntegratedUpdate::apply(state, DevicesChanged{gone}).state.chosen ==
          std::optional<std::string>("R2"));
  }
  SECTION("with a widget active, it stays") {
    state.active = only(WIDGET_SCRCPY);
    CHECK(IntegratedUpdate::apply(state, DevicesChanged{gone}).state.chosen ==
          std::optional<std::string>("R1"));
  }
  SECTION("while adb cannot be reached, it stays") {
    ports::DeviceSnapshot lost{{}, base::Error{base::ERROR_CODE_IO, "no adb"}};
    const Step step = IntegratedUpdate::apply(state, DevicesChanged{lost});
    CHECK(step.state.chosen == std::optional<std::string>("R1"));
    CHECK(step.state.devicesError.has_value());
  }
}

TEST_CASE("IntegratedUpdate: the only ready device is chosen by itself") {
  IntegratedState state;
  const auto listed = [&state](ports::DeviceSnapshot i_snapshot) {
    return IntegratedUpdate::apply(state, DevicesChanged{std::move(i_snapshot)})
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

TEST_CASE("IntegratedUpdate: Retry is one command for all three widgets") {
  const Step step =
      IntegratedUpdate::apply(withDevices(), DevicesRetryPressed{});
  REQUIRE(step.out.size() == 1U);
  CHECK(std::holds_alternative<RetryDevices>(step.out[0]));
}

TEST_CASE("IntegratedUpdate: the app tells which widgets are active") {
  const Step step = IntegratedUpdate::apply(
      withDevices(), WidgetsChanged{only(WIDGET_TERMINAL)});
  CHECK(step.state.active == only(WIDGET_TERMINAL));
  CHECK_FALSE(IntegratedUpdate::canChange(step.state));
}

}  // namespace iv::integrated
