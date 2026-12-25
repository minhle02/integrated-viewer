#include <array>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "AutoStart.h"

namespace iv::apps {
namespace {

using std::chrono::seconds;

constexpr seconds PATIENCE{30};

// A feature that the test sets up, and that keeps what it was sent.
class FakeLink final : public FeatureLink {
 public:
  bool active() const override { return isActive; }
  std::optional<std::string> chosen() const override { return device; }
  bool hasReady(const std::string& i_serial) const override {
    return ready == i_serial;
  }
  void choose(const std::string& i_serial) override { device = i_serial; }
  void stop() override {
    isActive = false;
    isLost = false;  // the user asked for it
  }
  bool lost() const override { return isLost; }
  void start() override {
    ++starts;
    isActive = true;
    isLost = false;
  }
  bool startable() const override { return canStart; }
  void refresh() override { ++refreshes; }

  // The device goes away while the widget runs, or comes back.
  void vanish() {
    ready.clear();
    if (isActive) {
      isActive = false;
      isLost = true;
    }
  }

  bool isActive = false;
  bool isLost = false;
  std::optional<std::string> device;
  std::string ready;
  uint32_t starts = 0U;
  bool canStart = true;
  uint32_t refreshes = 0U;
};

struct Rig {
  explicit Rig(const bool i_atStart = true)
      : autoStart(menubar::LinkSet()
                      .set(integrated::WIDGET_SCRCPY)
                      .set(integrated::WIDGET_TERMINAL),
                  i_atStart, now, PATIENCE) {}

  FakeLink& scrcpy() { return links[integrated::WIDGET_SCRCPY]; }
  FakeLink& terminal() { return links[integrated::WIDGET_TERMINAL]; }
  FakeLink& logcat() { return links[integrated::WIDGET_LOGCAT]; }
  FakeLink& second() { return links[integrated::WIDGET_SCRCPY_2]; }

  // The device of both widgets is ready, as in the bar.
  void deviceIsReady(const std::string& i_serial) {
    for (FakeLink& link : links) {
      link.ready = i_serial;
    }
  }

  // One frame, as the app has it: the hand-over gives the chosen device, then
  // this runs.
  void frame(const seconds i_later = seconds{0}) {
    now += i_later;
    for (FakeLink& link : links) {
      if (state.chosen && !link.active() && link.hasReady(*state.chosen)) {
        link.choose(*state.chosen);
      }
    }
    autoStart.run(state, pointers, dispatch, now);
  }

  AutoStart::Clock::time_point now{seconds{1000}};
  std::array<FakeLink, integrated::WIDGET_MAX> links;
  std::array<FeatureLink*, integrated::WIDGET_MAX> pointers{
      &links[0], &links[1], &links[2], &links[3]};
  menubar::MenuBarState state;
  std::vector<menubar::MenuBarMsg> sent;
  mvu::Dispatch<menubar::MenuBarMsg> dispatch{
      [this](menubar::MenuBarMsg i_msg) { sent.push_back(std::move(i_msg)); }};
  AutoStart autoStart;
};

}  // namespace

TEST_CASE(
    "AutoStart: at the start, it waits for the device, then starts once") {
  Rig rig;
  rig.frame();
  CHECK(rig.scrcpy().starts == 0U);
  CHECK(rig.terminal().starts == 0U);

  rig.frame(seconds{20});  // no device yet
  rig.state.chosen = "R1";
  rig.deviceIsReady("R1");
  rig.frame(seconds{5});
  CHECK(rig.scrcpy().starts == 1U);
  CHECK(rig.terminal().starts == 1U);
  CHECK(rig.logcat().starts == 0U);  // the log is for the user

  rig.frame();
  CHECK(rig.scrcpy().starts == 1U);
  CHECK(rig.terminal().starts == 1U);
}

TEST_CASE("AutoStart: at the start, it gives up when the time is over") {
  Rig rig;
  rig.frame(seconds{31});
  rig.state.chosen = "R1";
  rig.deviceIsReady("R1");
  rig.frame();
  CHECK(rig.scrcpy().starts == 0U);
  CHECK(rig.terminal().starts == 0U);
}

TEST_CASE("AutoStart: with no start asked for, it starts nothing") {
  Rig rig(false);
  rig.state.chosen = "R1";
  rig.deviceIsReady("R1");
  rig.frame();
  CHECK(rig.scrcpy().starts == 0U);
  CHECK(rig.terminal().starts == 0U);
}

TEST_CASE("AutoStart: a widget that the user started is not started again") {
  Rig rig;
  rig.state.chosen = "R1";
  rig.scrcpy().isActive = true;
  rig.scrcpy().device = "R1";
  rig.deviceIsReady("R1");
  rig.frame();
  CHECK(rig.scrcpy().starts == 0U);
  CHECK(rig.terminal().starts == 1U);
}

TEST_CASE("AutoStart: a widget that the user stopped stays stopped") {
  Rig rig;
  rig.state.chosen = "R1";
  rig.deviceIsReady("R1");
  rig.frame();
  REQUIRE(rig.scrcpy().starts == 1U);
  REQUIRE(rig.terminal().starts == 1U);

  rig.frame(seconds{1});
  rig.scrcpy().stop();
  rig.terminal().stop();
  rig.frame(seconds{1});
  // The device goes and comes back: nothing starts.
  rig.state.chosen.reset();
  rig.deviceIsReady("");
  rig.frame(seconds{1});
  rig.state.chosen = "R1";
  rig.deviceIsReady("R1");
  rig.frame(seconds{1});
  CHECK(rig.scrcpy().starts == 1U);
  CHECK(rig.terminal().starts == 1U);
}

TEST_CASE("AutoStart: after the device went away it starts when it is back") {
  Rig rig;
  rig.state.chosen = "R1";
  rig.deviceIsReady("R1");
  rig.frame();
  rig.frame(seconds{100});  // it runs for a while

  for (FakeLink& link : rig.links) {
    link.vanish();
  }
  rig.state.chosen.reset();  // the bar lets go of a device that is gone
  rig.frame(seconds{1});
  CHECK(rig.scrcpy().starts == 1U);

  rig.frame(seconds{25});
  rig.deviceIsReady("R1");
  rig.frame(seconds{1});
  // The bar chooses the device as for a click, asked once for each widget.
  REQUIRE_FALSE(rig.sent.empty());
  for (const menubar::MenuBarMsg& msg : rig.sent) {
    CHECK(std::get<menubar::DevicePicked>(msg).serial == "R1");
  }
  rig.state.chosen = "R1";
  rig.frame();
  CHECK(rig.scrcpy().starts == 2U);
  CHECK(rig.terminal().starts == 2U);
}

TEST_CASE("AutoStart: after the device went away it gives up after the time") {
  Rig rig;
  rig.state.chosen = "R1";
  rig.deviceIsReady("R1");
  rig.frame();
  rig.scrcpy().vanish();
  rig.frame(seconds{1});
  rig.frame(seconds{31});
  rig.scrcpy().ready = "R1";
  rig.frame(seconds{1});
  CHECK(rig.scrcpy().starts == 1U);
}

TEST_CASE("AutoStart: an end with the device still there starts nothing") {
  Rig rig;
  rig.state.chosen = "R1";
  rig.deviceIsReady("R1");
  rig.frame();
  // The mirror ends with an error, but the device never went.
  rig.scrcpy().isActive = false;
  rig.scrcpy().isLost = true;
  rig.frame(seconds{1});
  rig.frame(seconds{5});
  CHECK(rig.scrcpy().starts == 1U);
}

TEST_CASE("AutoStart: another device chosen meanwhile ends the wait") {
  Rig rig;
  rig.state.chosen = "R1";
  rig.deviceIsReady("R1");
  rig.frame();
  rig.scrcpy().vanish();
  rig.frame(seconds{1});
  rig.state.chosen = "R2";
  rig.scrcpy().ready = "R1";
  rig.frame(seconds{1});
  CHECK(rig.scrcpy().starts == 1U);
  CHECK(rig.sent.empty());
}

TEST_CASE(
    "AutoStart: the bar is not asked to change device while a widget runs") {
  Rig rig;
  rig.state.chosen = "R1";
  rig.deviceIsReady("R1");
  rig.frame();
  rig.scrcpy().vanish();
  rig.state.chosen.reset();
  rig.state.active.set(integrated::WIDGET_TERMINAL);
  rig.frame(seconds{1});
  rig.scrcpy().ready = "R1";
  rig.frame(seconds{1});
  CHECK(rig.sent.empty());
}

TEST_CASE(
    "AutoStart: a widget that is not startable is refreshed every 2 s, then "
    "starts") {
  Rig rig;
  rig.scrcpy().canStart = false;
  rig.state.chosen = "R1";
  rig.deviceIsReady("R1");
  rig.frame();
  CHECK(rig.scrcpy().starts == 0U);
  CHECK(rig.terminal().starts == 1U);  // the other widget does not wait
  CHECK(rig.scrcpy().refreshes == 0U);
  rig.frame(seconds{1});
  CHECK(rig.scrcpy().refreshes == 0U);
  rig.frame(seconds{1});
  CHECK(rig.scrcpy().refreshes == 1U);
  rig.frame(seconds{2});
  CHECK(rig.scrcpy().refreshes == 2U);
  // The display came: it starts, and is not refreshed any more.
  rig.scrcpy().canStart = true;
  rig.frame(seconds{1});
  CHECK(rig.scrcpy().starts == 1U);
  rig.frame(seconds{4});
  CHECK(rig.scrcpy().refreshes == 2U);
}

TEST_CASE(
    "AutoStart: a widget that is never startable gives up after the time") {
  Rig rig;
  rig.scrcpy().canStart = false;
  rig.state.chosen = "R1";
  rig.deviceIsReady("R1");
  rig.frame();
  for (uint32_t second = 0U; second < 40U; ++second) {
    rig.frame(seconds{1});
  }
  const uint32_t refreshes = rig.scrcpy().refreshes;
  CHECK(refreshes > 10U);
  CHECK(refreshes < 16U);
  // After the wait, no refresh, and no start even when it becomes startable.
  rig.scrcpy().canStart = true;
  rig.frame(seconds{4});
  CHECK(rig.scrcpy().refreshes == refreshes);
  CHECK(rig.scrcpy().starts == 0U);
}

namespace {

// Both mirrors and the terminal, as the layout with two mirrors has them.
menubar::LinkSet twoMirrors() {
  return menubar::LinkSet()
      .set(integrated::WIDGET_SCRCPY)
      .set(integrated::WIDGET_TERMINAL)
      .set(integrated::WIDGET_SCRCPY_2);
}

}  // namespace

TEST_CASE(
    "AutoStart: the widgets of a layout start by themselves, not the log") {
  CHECK(AutoStart::widgetsOf(integrated::LAYOUT_MIRROR_TERMINAL_LOGCAT) ==
        menubar::LinkSet()
            .set(integrated::WIDGET_SCRCPY)
            .set(integrated::WIDGET_TERMINAL));
  CHECK(AutoStart::widgetsOf(integrated::LAYOUT_TWO_MIRRORS_TERMINAL) ==
        twoMirrors());
  const menubar::LinkSet mirrors = menubar::LinkSet()
                                       .set(integrated::WIDGET_SCRCPY)
                                       .set(integrated::WIDGET_SCRCPY_2);
  CHECK(AutoStart::widgetsOf(integrated::LAYOUT_TWO_MIRRORS) == mirrors);
  CHECK(AutoStart::widgetsOf(integrated::LAYOUT_TWO_MIRRORS_LOGCAT) == mirrors);
}

TEST_CASE("AutoStart: a widget that watch adds waits, then starts") {
  Rig rig;
  rig.state.chosen = "R1";
  rig.deviceIsReady("R1");
  rig.frame();
  REQUIRE(rig.scrcpy().starts == 1U);
  CHECK(rig.second().starts == 0U);  // not watched yet

  rig.second().canStart = false;  // no display yet
  rig.autoStart.watch(twoMirrors(), rig.now);
  rig.frame(seconds{3});
  CHECK(rig.second().starts == 0U);
  rig.second().canStart = true;
  rig.frame(seconds{1});
  CHECK(rig.second().starts == 1U);
  // The others started before: they are not started again.
  CHECK(rig.scrcpy().starts == 1U);
  CHECK(rig.terminal().starts == 1U);
}

TEST_CASE("AutoStart: a widget that watch adds gives up after the time") {
  Rig rig(false);
  rig.state.chosen = "R1";
  rig.autoStart.watch(twoMirrors(), rig.now);
  rig.frame(seconds{31});
  rig.deviceIsReady("R1");
  rig.frame();
  CHECK(rig.second().starts == 0U);
  // Only the new widget waits: the others were watched before.
  CHECK(rig.scrcpy().starts == 0U);
}

TEST_CASE("AutoStart: a widget that leaves the set does not start") {
  Rig rig;
  rig.autoStart.watch(twoMirrors(), rig.now);
  rig.frame();
  rig.autoStart.watch(menubar::LinkSet()
                          .set(integrated::WIDGET_SCRCPY)
                          .set(integrated::WIDGET_TERMINAL),
                      rig.now);
  rig.state.chosen = "R1";
  rig.deviceIsReady("R1");
  rig.frame(seconds{1});
  CHECK(rig.second().starts == 0U);
  CHECK(rig.scrcpy().starts == 1U);
}

}  // namespace iv::apps
