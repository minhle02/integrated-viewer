#include <catch2/catch_test_macros.hpp>
#include <variant>

#include "iv/integrated/app/IntegratedUpdate.h"

namespace iv::integrated {

TEST_CASE("IntegratedUpdate: PagePicked sets the page") {
  const auto step = IntegratedUpdate::apply({}, PagePicked{PAGE_LOGCAT});
  CHECK(step.state.page == PAGE_LOGCAT);
  CHECK(step.out.empty());
  CHECK(IntegratedUpdate::apply(step.state, PagePicked{PAGE_INTEGRATED})
            .state.page == PAGE_INTEGRATED);
  // A page that is not there changes nothing.
  CHECK(IntegratedUpdate::apply(step.state, PagePicked{PAGE_MAX}).state.page ==
        PAGE_LOGCAT);
}

namespace {

// The state with the layout of two mirrors, and these widgets active.
IntegratedState twoMirrors(const WidgetSet i_active) {
  IntegratedState state;
  state.layout = LAYOUT_TWO_MIRRORS_TERMINAL;
  state.active = i_active;
  return state;
}

}  // namespace

TEST_CASE("IntegratedUpdate: each layout has three widgets") {
  CHECK(IntegratedUpdate::widgetsOf(LAYOUT_MIRROR_TERMINAL_LOGCAT) ==
        WidgetSet().set(WIDGET_SCRCPY).set(WIDGET_TERMINAL).set(WIDGET_LOGCAT));
  CHECK(
      IntegratedUpdate::widgetsOf(LAYOUT_TWO_MIRRORS_TERMINAL) ==
      WidgetSet().set(WIDGET_SCRCPY).set(WIDGET_TERMINAL).set(WIDGET_SCRCPY_2));
  CHECK(IntegratedUpdate::widgetsOf(LAYOUT_MAX).none());
}

TEST_CASE("IntegratedUpdate: a pick that stops nothing changes the layout") {
  // The mirror and the terminal run: both layouts have them.
  IntegratedState state;
  state.active = WidgetSet().set(WIDGET_SCRCPY).set(WIDGET_TERMINAL);
  const auto step =
      IntegratedUpdate::apply(state, LayoutPicked{LAYOUT_TWO_MIRRORS_TERMINAL});
  CHECK(step.state.layout == LAYOUT_TWO_MIRRORS_TERMINAL);
  CHECK_FALSE(step.state.pending.has_value());
  REQUIRE(step.out.size() == 1U);
  const auto* const keep = std::get_if<KeepLayout>(step.out.data());
  REQUIRE(keep != nullptr);
  CHECK(keep->layout == LAYOUT_TWO_MIRRORS_TERMINAL);
}

TEST_CASE(
    "IntegratedUpdate: a pick that takes away the logcat widget while it "
    "streams changes the layout at once") {
  IntegratedState state;
  state.active = WidgetSet().set(WIDGET_LOGCAT);
  const auto step =
      IntegratedUpdate::apply(state, LayoutPicked{LAYOUT_TWO_MIRRORS_TERMINAL});
  CHECK(step.state.layout == LAYOUT_TWO_MIRRORS_TERMINAL);
  CHECK_FALSE(step.state.pending.has_value());
  CHECK(step.out.size() == 1U);
}

TEST_CASE(
    "IntegratedUpdate: a pick that stops the second mirror asks, and Yes "
    "stops it") {
  const auto asked =
      IntegratedUpdate::apply(twoMirrors(WidgetSet().set(WIDGET_SCRCPY_2)),
                              LayoutPicked{LAYOUT_MIRROR_TERMINAL_LOGCAT});
  CHECK(asked.state.layout == LAYOUT_TWO_MIRRORS_TERMINAL);
  CHECK(asked.state.pending == LAYOUT_MIRROR_TERMINAL_LOGCAT);
  CHECK(asked.out.empty());
  // Another pick while the dialog is open changes nothing.
  CHECK(IntegratedUpdate::apply(asked.state,
                                LayoutPicked{LAYOUT_MIRROR_TERMINAL_LOGCAT})
            .out.empty());

  const auto yes = IntegratedUpdate::apply(asked.state, LayoutConfirmed{});
  CHECK(yes.state.layout == LAYOUT_MIRROR_TERMINAL_LOGCAT);
  CHECK_FALSE(yes.state.pending.has_value());
  REQUIRE(yes.out.size() == 2U);
  const auto* const stop = std::get_if<StopWidgets>(yes.out.data());
  REQUIRE(stop != nullptr);
  CHECK(stop->which == WidgetSet().set(WIDGET_SCRCPY_2));
  const auto* const keep = std::get_if<KeepLayout>(&yes.out.back());
  REQUIRE(keep != nullptr);
  CHECK(keep->layout == LAYOUT_MIRROR_TERMINAL_LOGCAT);
}

TEST_CASE("IntegratedUpdate: No changes nothing") {
  const auto asked =
      IntegratedUpdate::apply(twoMirrors(WidgetSet().set(WIDGET_SCRCPY_2)),
                              LayoutPicked{LAYOUT_MIRROR_TERMINAL_LOGCAT});
  const auto no = IntegratedUpdate::apply(asked.state, LayoutCancelled{});
  CHECK(no.state.layout == LAYOUT_TWO_MIRRORS_TERMINAL);
  CHECK_FALSE(no.state.pending.has_value());
  CHECK(no.out.empty());
  // Yes with nothing asked does nothing.
  CHECK(IntegratedUpdate::apply(no.state, LayoutConfirmed{}).out.empty());
}

TEST_CASE("IntegratedUpdate: a pick of the layout now does nothing") {
  const auto step = IntegratedUpdate::apply(
      twoMirrors({}), LayoutPicked{LAYOUT_TWO_MIRRORS_TERMINAL});
  CHECK(step.state.layout == LAYOUT_TWO_MIRRORS_TERMINAL);
  CHECK(step.out.empty());
  CHECK(IntegratedUpdate::apply(step.state, LayoutPicked{LAYOUT_MAX})
            .out.empty());
}

TEST_CASE("IntegratedUpdate: WidgetsActive sets the active widgets") {
  const WidgetSet active = WidgetSet().set(WIDGET_TERMINAL);
  const auto step = IntegratedUpdate::apply({}, WidgetsActive{active});
  CHECK(step.state.active == active);
  CHECK(step.out.empty());
}

}  // namespace iv::integrated
