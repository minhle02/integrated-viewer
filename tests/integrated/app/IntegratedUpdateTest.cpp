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
  CHECK(IntegratedUpdate::apply(step.state, PagePicked{PAGE_SETTINGS})
            .state.page == PAGE_SETTINGS);
  // A page that is not there changes nothing.
  CHECK(IntegratedUpdate::apply(step.state, PagePicked{PAGE_MAX}).state.page ==
        PAGE_LOGCAT);
}

TEST_CASE("IntegratedUpdate: which pages have a view of the log") {
  IntegratedState state;
  CHECK(IntegratedUpdate::showsLog(state));
  state.layout = LAYOUT_TWO_MIRRORS;
  CHECK_FALSE(IntegratedUpdate::showsLog(state));
  state.page = PAGE_LOGCAT;
  CHECK(IntegratedUpdate::showsLog(state));
  state.page = PAGE_PLUGIN;
  CHECK_FALSE(IntegratedUpdate::showsLog(state));
}

TEST_CASE("IntegratedUpdate: a page of a plugin shows until it is gone") {
  const PluginPageRef apps{.plugin = "app-manager", .id = "apps"};
  // PagePicked cannot name a plugin's page.
  CHECK(IntegratedUpdate::apply({}, PagePicked{PAGE_PLUGIN}).state.page ==
        PAGE_INTEGRATED);
  const auto step = IntegratedUpdate::apply({}, PluginPagePicked{apps});
  CHECK(step.state.page == PAGE_PLUGIN);
  CHECK(step.state.pluginPage == apps);
  CHECK(step.out.empty());
  // Still there: it stays.
  const auto kept =
      IntegratedUpdate::apply(step.state, PluginPagesChanged{{apps}});
  CHECK(kept.state.page == PAGE_PLUGIN);
  // Gone: the Integrated page shows.
  const auto gone = IntegratedUpdate::apply(
      step.state, PluginPagesChanged{{{.plugin = "app-manager", .id = "x"}}});
  CHECK(gone.state.page == PAGE_INTEGRATED);
  // Another page shows: nothing changes.
  IntegratedState logcat;
  logcat.page = PAGE_LOGCAT;
  CHECK(IntegratedUpdate::apply(logcat, PluginPagesChanged{}).state.page ==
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

TEST_CASE("IntegratedUpdate: the widgets of each layout") {
  CHECK(IntegratedUpdate::widgetsOf(LAYOUT_MIRROR_TERMINAL_LOGCAT) ==
        WidgetSet().set(WIDGET_SCRCPY).set(WIDGET_TERMINAL).set(WIDGET_LOGCAT));
  CHECK(
      IntegratedUpdate::widgetsOf(LAYOUT_TWO_MIRRORS_TERMINAL) ==
      WidgetSet().set(WIDGET_SCRCPY).set(WIDGET_TERMINAL).set(WIDGET_SCRCPY_2));
  // One widget under the first mirror.
  CHECK(IntegratedUpdate::widgetsOf(LAYOUT_TWO_MIRRORS) ==
        WidgetSet().set(WIDGET_SCRCPY).set(WIDGET_SCRCPY_2));
  CHECK(IntegratedUpdate::widgetsOf(LAYOUT_TWO_MIRRORS_LOGCAT) ==
        WidgetSet().set(WIDGET_SCRCPY).set(WIDGET_LOGCAT).set(WIDGET_SCRCPY_2));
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

TEST_CASE(
    "IntegratedUpdate: a pick that stops the terminal asks, and Yes stops "
    "it") {
  IntegratedState state;
  state.active = WidgetSet().set(WIDGET_SCRCPY).set(WIDGET_TERMINAL);
  const auto asked =
      IntegratedUpdate::apply(state, LayoutPicked{LAYOUT_TWO_MIRRORS});
  CHECK(asked.state.layout == LAYOUT_MIRROR_TERMINAL_LOGCAT);
  CHECK(asked.state.pending == LAYOUT_TWO_MIRRORS);
  CHECK(asked.out.empty());

  const auto yes = IntegratedUpdate::apply(asked.state, LayoutConfirmed{});
  CHECK(yes.state.layout == LAYOUT_TWO_MIRRORS);
  REQUIRE(yes.out.size() == 2U);
  const auto* const stop = std::get_if<StopWidgets>(yes.out.data());
  REQUIRE(stop != nullptr);
  CHECK(stop->which == WidgetSet().set(WIDGET_TERMINAL));
}

TEST_CASE(
    "IntegratedUpdate: a pick that brings the logcat widget back stops "
    "nothing") {
  // Two mirrors run in "Two mirrors": "Two mirrors, logcat" has both.
  IntegratedState state;
  state.layout = LAYOUT_TWO_MIRRORS;
  state.active = WidgetSet().set(WIDGET_SCRCPY).set(WIDGET_SCRCPY_2);
  const auto step =
      IntegratedUpdate::apply(state, LayoutPicked{LAYOUT_TWO_MIRRORS_LOGCAT});
  CHECK(step.state.layout == LAYOUT_TWO_MIRRORS_LOGCAT);
  CHECK_FALSE(step.state.pending.has_value());
  CHECK(step.out.size() == 1U);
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

TEST_CASE("IntegratedUpdate: AlignPicked changes that mirror and keeps it") {
  const auto step = IntegratedUpdate::apply(
      {}, AlignPicked{MIRROR_SECOND, PICTURE_ALIGN_RIGHT});
  CHECK(step.state.aligns.at(MIRROR_SECOND) == PICTURE_ALIGN_RIGHT);
  CHECK(step.state.aligns.at(MIRROR_FIRST) == PICTURE_ALIGN_CENTER);
  REQUIRE(step.out.size() == 1U);
  const auto* const keep = std::get_if<KeepAlign>(step.out.data());
  REQUIRE(keep != nullptr);
  CHECK(keep->mirror == MIRROR_SECOND);
  CHECK(keep->align == PICTURE_ALIGN_RIGHT);
}

TEST_CASE("IntegratedUpdate: an alignment that changes nothing gives nothing") {
  IntegratedState state;
  state.aligns.at(MIRROR_FIRST) = PICTURE_ALIGN_LEFT;
  for (const AlignPicked picked :
       {AlignPicked{MIRROR_FIRST, PICTURE_ALIGN_LEFT},
        AlignPicked{MIRROR_MAX, PICTURE_ALIGN_RIGHT},
        AlignPicked{MIRROR_FIRST, PICTURE_ALIGN_MAX}}) {
    const auto step = IntegratedUpdate::apply(state, picked);
    CHECK(step.state.aligns == state.aligns);
    CHECK(step.out.empty());
  }
}

TEST_CASE("IntegratedUpdate: a change of layout keeps the alignments") {
  IntegratedState state;
  state.aligns = {PICTURE_ALIGN_LEFT, PICTURE_ALIGN_RIGHT};
  const auto two =
      IntegratedUpdate::apply(state, LayoutPicked{LAYOUT_TWO_MIRRORS_TERMINAL});
  CHECK(two.state.aligns == state.aligns);
  const auto one = IntegratedUpdate::apply(
      two.state, LayoutPicked{LAYOUT_MIRROR_TERMINAL_LOGCAT});
  CHECK(one.state.aligns == state.aligns);
}

TEST_CASE("IntegratedUpdate: WidgetsActive sets the active widgets") {
  const WidgetSet active = WidgetSet().set(WIDGET_TERMINAL);
  const auto step = IntegratedUpdate::apply({}, WidgetsActive{active});
  CHECK(step.state.active == active);
  CHECK(step.out.empty());
}

TEST_CASE("IntegratedUpdate: no page before the first page shows") {
  IntegratedState state;
  state.home = PAGE_LOGCAT;
  state.page = PAGE_LOGCAT;

  auto step = IntegratedUpdate::apply(state, PagePicked{PAGE_INTEGRATED});
  CHECK(step.state.page == PAGE_LOGCAT);

  step = IntegratedUpdate::apply(step.state, PagePicked{PAGE_SETTINGS});
  CHECK(step.state.page == PAGE_SETTINGS);

  // The page of a plugin that is gone gives way to the first page.
  step =
      IntegratedUpdate::apply(step.state, PluginPagePicked{{"plugin", "page"}});
  step = IntegratedUpdate::apply(step.state, PluginPagesChanged{});
  CHECK(step.state.page == PAGE_LOGCAT);
}

}  // namespace iv::integrated
