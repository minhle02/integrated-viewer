// The bar of the status line, as the app handles a load and new filters.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <cstdint>
#include <optional>

#include "iv/logcat/app/AppUpdate.h"
#include "iv/logcat/app/LoadBar.h"
#include "iv/mvu/Compose.h"
#include "iv/ports/FileRefs.h"

namespace iv::logcat {
namespace {

using Catch::Matchers::WithinAbs;

void apply(AppState& o_state, const AppMsg& i_msg) {
  mvu::Compose::child<AppUpdate>(o_state, i_msg);
}

// One file that is being loaded, as load 1.
AppState loading() {
  AppState state;
  apply(state, ToFiles{FilesChosen{
                   ports::FileRefs::of(ports::VOLUME_ID_FILES, {"a.log"})}});
  apply(state, ToFiles{FilesOpenPressed{}});
  return state;
}

// The engine has loaded i_percent of the file.
void load(AppState& o_state, const uint64_t i_percent) {
  apply(o_state, EngineEvent{LoadProgress{1U, 0U, 1U, i_percent, 100U,
                                          i_percent * 10U}});
}

// A level of the quick filter is toggled, and the engine takes it.
void filter(AppState& o_state) {
  apply(o_state, ToFilters{LevelToggled{LOG_LEVEL_ERROR}});
  apply(o_state, RequestReplied{REQUEST_ORIGIN_FILTERS, std::nullopt});
}

// How far the log panel's view 1 has got.
void check(AppState& o_state, const uint64_t i_checked,
           const uint64_t i_toCheck) {
  apply(o_state, EngineEvent{PanelProgress{1U, PANEL_LOG, 1U, 0U, i_checked,
                                           i_toCheck}});
}

// What the bar shows, or -1 if there is none.
double barOf(const AppState& i_state) {
  return LoadBar::done(i_state).value_or(-1.0);
}

TEST_CASE("The bar starts again for new filters during a load") {
  AppState state = loading();
  load(state, 45U);
  CHECK_THAT(barOf(state), WithinAbs(0.45, 1e-9));

  filter(state);
  CHECK_THAT(barOf(state), WithinAbs(0.0, 1e-9));
  check(state, 0U, 450U);
  CHECK_THAT(barOf(state), WithinAbs(0.0, 1e-9));

  // Half of what is loaded is checked, which is half of 45% of the file.
  check(state, 225U, 450U);
  CHECK_THAT(barOf(state), WithinAbs(0.225, 1e-9));
  // The filtering has caught up, and the load goes on.
  check(state, 450U, 450U);
  CHECK_THAT(barOf(state), WithinAbs(0.45, 1e-9));
  load(state, 80U);
  check(state, 800U, 800U);
  CHECK_THAT(barOf(state), WithinAbs(0.8, 1e-9));

  load(state, 100U);
  check(state, 1000U, 1000U);
  apply(state, EngineEvent{LoadFinished{1U}});
  apply(state, EngineEvent{PanelFinished{1U, PANEL_LOG, 1U}});
  CHECK_FALSE(LoadBar::done(state).has_value());
}

TEST_CASE("The bar goes on from where it is when the load ends first") {
  AppState state = loading();
  load(state, 100U);
  filter(state);
  check(state, 300U, 1000U);
  CHECK_THAT(barOf(state), WithinAbs(0.3, 1e-9));

  apply(state, EngineEvent{LoadFinished{1U}});
  CHECK_THAT(barOf(state), WithinAbs(0.3, 1e-9));
}

}  // namespace
}  // namespace iv::logcat
