#include <catch2/catch_test_macros.hpp>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/scrcpy/app/MirrorUpdate.h"
#include "iv/scrcpy/core/Letterbox.h"

namespace iv::scrcpy {
namespace {

using Step = mvu::Step<MirrorState, MirrorCmd>;

MirrorState withDevice() {
  MirrorState state;
  state.devices = {{"R1", ports::DEVICE_STATUS_READY},
                   {"R2", ports::DEVICE_STATUS_OTHER}};
  return state;
}

MirrorState chosenState() {
  Step step = MirrorUpdate::apply(withDevice(), DeviceChosen{"R1"});
  return std::move(step.state);
}

// A state with a mirror that runs, with a video of 800x1600.
MirrorState runningState() {
  MirrorState state = chosenState();
  state = MirrorUpdate::apply(std::move(state), StartPressed{}).state;
  const uint64_t ticket = state.ticket;
  state =
      MirrorUpdate::apply(std::move(state),
                          FromMirror{Started{ticket, "Tablet", 800U, 1600U}})
          .state;
  return state;
}

template <typename T>
const T* firstOf(const Step& i_step) {
  for (const MirrorCmd& cmd : i_step.out) {
    if (const T* const found = std::get_if<T>(&cmd)) {
      return found;
    }
  }
  return nullptr;
}

const Touch* touchOf(const MirrorCmd& i_cmd) {
  if (const auto* const send = std::get_if<SendControl>(&i_cmd)) {
    return std::get_if<Touch>(&send->message);
  }
  return nullptr;
}

Step pointer(MirrorState i_state, TouchAction i_action, uint32_t i_x,
             uint32_t i_y) {
  return MirrorUpdate::apply(std::move(i_state), Pointer{i_action, i_x, i_y});
}

}  // namespace

TEST_CASE("MirrorUpdate: choosing a ready device asks for its displays") {
  const Step step = MirrorUpdate::apply(withDevice(), DeviceChosen{"R1"});
  CHECK(step.state.chosen == "R1");
  const auto* const list = firstOf<ListDisplays>(step);
  REQUIRE(list != nullptr);
  CHECK(list->serial == "R1");
  CHECK(list->ticket == step.state.listTicket);
}

TEST_CASE("MirrorUpdate: a device that is not ready cannot be chosen") {
  const Step step = MirrorUpdate::apply(withDevice(), DeviceChosen{"R2"});
  CHECK_FALSE(step.state.chosen);
  CHECK(step.out.empty());
}

TEST_CASE("MirrorUpdate: the displays listed set the display") {
  MirrorState state = chosenState();
  const uint64_t ticket = state.listTicket;
  // The first display of the list is the one picked.
  state = MirrorUpdate::apply(
              std::move(state),
              FromMirror{DisplaysListed{
                  ticket,
                  {{3U, 10U, 20U, std::nullopt}, {5U, 11U, 21U, std::nullopt}},
                  {}}})
              .state;
  CHECK(state.displays.size() == 2U);
  CHECK(state.displayId == 3U);
  state = MirrorUpdate::apply(std::move(state), DisplayChosen{5U}).state;
  CHECK(state.displayId == 5U);
}

TEST_CASE("MirrorUpdate: a display that is still there stays picked") {
  MirrorState state = chosenState();
  state.displayId = 5U;
  const uint64_t ticket = state.listTicket;
  state = MirrorUpdate::apply(
              std::move(state),
              FromMirror{DisplaysListed{
                  ticket,
                  {{3U, 10U, 20U, std::nullopt}, {5U, 1U, 2U, std::nullopt}},
                  {}}})
              .state;
  CHECK(state.displayId == 5U);
}

TEST_CASE("MirrorUpdate: a list with an old ticket changes nothing") {
  const MirrorState state = chosenState();
  const MirrorState after =
      MirrorUpdate::apply(
          state, FromMirror{DisplaysListed{
                     state.listTicket + 7U, {{3U, 1U, 2U, std::nullopt}}, {}}})
          .state;
  CHECK(after.displays.empty());
}

TEST_CASE("MirrorUpdate: Start needs a device, and starts once") {
  CHECK(MirrorUpdate::apply(withDevice(), StartPressed{}).out.empty());

  const Step step = MirrorUpdate::apply(chosenState(), StartPressed{});
  const auto* const start = firstOf<StartMirror>(step);
  REQUIRE(start != nullptr);
  CHECK(start->request.serial == "R1");
  CHECK(start->request.ticket == step.state.ticket);
  CHECK(std::holds_alternative<MirrorPushing>(step.state.phase));
  CHECK(MirrorUpdate::apply(step.state, StartPressed{}).out.empty());
}

TEST_CASE("MirrorUpdate: the events of the mirror set the phase") {
  MirrorState state = MirrorUpdate::apply(chosenState(), StartPressed{}).state;
  const uint64_t ticket = state.ticket;
  state = MirrorUpdate::apply(
              std::move(state),
              FromMirror{PhaseChanged{ticket, MIRROR_STEP_STARTING}})
              .state;
  CHECK(std::holds_alternative<MirrorStarting>(state.phase));
  state =
      MirrorUpdate::apply(std::move(state),
                          FromMirror{Started{ticket, "Tablet", 800U, 1600U}})
          .state;
  REQUIRE(std::holds_alternative<MirrorRunning>(state.phase));
  CHECK(std::get<MirrorRunning>(state.phase).deviceName == "Tablet");
  CHECK(state.videoWidth == 800U);
  CHECK(state.videoHeight == 1600U);
}

TEST_CASE("MirrorUpdate: an event with an old ticket changes nothing") {
  const MirrorState state = runningState();
  const MirrorState after =
      MirrorUpdate::apply(state, FromMirror{Stopped{state.ticket + 1U, {}}})
          .state;
  CHECK(std::holds_alternative<MirrorRunning>(after.phase));
}

TEST_CASE("MirrorUpdate: a mirror that ends by itself keeps its error") {
  const MirrorState state = runningState();
  const MirrorState after =
      MirrorUpdate::apply(
          state, FromMirror{Stopped{state.ticket,
                                    base::Error{base::ERROR_CODE_IO, "gone"}}})
          .state;
  REQUIRE(std::holds_alternative<MirrorStopped>(after.phase));
  CHECK(std::get<MirrorStopped>(after.phase).error);
  CHECK(after.videoWidth == 800U);  // the last picture keeps its size
}

TEST_CASE("MirrorUpdate: Stop stops, and the next start has a new ticket") {
  const MirrorState state = runningState();
  const Step step = MirrorUpdate::apply(state, StopPressed{});
  CHECK(firstOf<StopMirror>(step) != nullptr);
  CHECK(std::holds_alternative<MirrorStopped>(step.state.phase));
  CHECK(step.state.ticket != state.ticket);
  // The Stopped event of the stopped mirror is old now.
  const MirrorState after =
      MirrorUpdate::apply(step.state, FromMirror{Stopped{state.ticket, {}}})
          .state;
  CHECK(after.ticket == step.state.ticket);
}

TEST_CASE("MirrorUpdate: a new start forgets the size of the last mirror") {
  MirrorState state = runningState();
  state = MirrorUpdate::apply(std::move(state), StopPressed{}).state;
  state = MirrorUpdate::apply(std::move(state), StartPressed{}).state;
  CHECK(state.videoWidth == 0U);
}

TEST_CASE("MirrorUpdate: a touch has the video size of the state") {
  const Step down = pointer(runningState(), TOUCH_ACTION_DOWN, 10U, 20U);
  REQUIRE(down.out.size() == 1U);
  const Touch* const touch = touchOf(down.out.front());
  REQUIRE(touch != nullptr);
  CHECK(touch->action == TOUCH_ACTION_DOWN);
  CHECK(touch->x == 10U);
  CHECK(touch->y == 20U);
  CHECK(touch->videoWidth == 800U);
  CHECK(touch->videoHeight == 1600U);
  CHECK(down.state.pressed == VideoPoint{10U, 20U});

  const Step up = pointer(down.state, TOUCH_ACTION_UP, 11U, 21U);
  REQUIRE(up.out.size() == 1U);
  CHECK(touchOf(up.out.front())->action == TOUCH_ACTION_UP);
  CHECK_FALSE(up.state.pressed);
}

TEST_CASE("MirrorUpdate: a press on a bar sends nothing") {
  // The view asks Letterbox, which has no point for a bar: so no Pointer.
  const Rect area{0.0F, 0.0F, 1000.0F, 800.0F};  // the picture is 300..700
  const VideoSize video{800U, 1600U};
  CHECK_FALSE(Letterbox::toVideo({100.0F, 400.0F}, area, video));
  CHECK_FALSE(Letterbox::toVideo({900.0F, 400.0F}, area, video));
  // A move with no press before it, which a bar press leads to, means nothing.
  const Step move = pointer(runningState(), TOUCH_ACTION_MOVE, 5U, 5U);
  CHECK(move.out.empty());
}

TEST_CASE("MirrorUpdate: a drag off each edge goes on at the edge") {
  const Rect area{0.0F, 0.0F, 1000.0F, 800.0F};
  const VideoSize video{800U, 1600U};
  struct Case {
    ScreenPoint mouse;
    VideoPoint expected;
  };
  const Case cases[] = {
      {{-50.0F, 400.0F}, {0U, 800U}},     // left
      {{2000.0F, 400.0F}, {799U, 800U}},  // right
      {{500.0F, -50.0F}, {400U, 0U}},     // above
      {{500.0F, 2000.0F}, {400U, 1599U}}  // below
  };
  for (const Case& one : cases) {
    const VideoPoint at = Letterbox::clampToVideo(one.mouse, area, video);
    CHECK(at == one.expected);
    MirrorState state =
        pointer(runningState(), TOUCH_ACTION_DOWN, 400U, 800U).state;
    const Step move = pointer(std::move(state), TOUCH_ACTION_MOVE, at.x, at.y);
    REQUIRE(move.out.size() == 1U);
    const Touch* const touch = touchOf(move.out.front());
    REQUIRE(touch != nullptr);
    CHECK(touch->x == one.expected.x);
    CHECK(touch->y == one.expected.y);
    CHECK(touch->action == TOUCH_ACTION_MOVE);
  }
}

TEST_CASE("MirrorUpdate: a second DOWN is ignored") {
  const MirrorState state =
      pointer(runningState(), TOUCH_ACTION_DOWN, 1U, 2U).state;
  const Step again = pointer(state, TOUCH_ACTION_DOWN, 30U, 40U);
  CHECK(again.out.empty());
  CHECK(again.state.pressed == VideoPoint{1U, 2U});
}

TEST_CASE("MirrorUpdate: an UP with no DOWN is ignored") {
  CHECK(pointer(runningState(), TOUCH_ACTION_UP, 1U, 2U).out.empty());
}

TEST_CASE("MirrorUpdate: a touch is ignored when no mirror runs") {
  CHECK(pointer(chosenState(), TOUCH_ACTION_DOWN, 1U, 2U).out.empty());
}

TEST_CASE("MirrorUpdate: Stop during a drag sends UP before it stops") {
  const MirrorState state =
      pointer(runningState(), TOUCH_ACTION_DOWN, 7U, 9U).state;
  const Step step = MirrorUpdate::apply(state, StopPressed{});
  REQUIRE(step.out.size() == 2U);
  const Touch* const touch = touchOf(step.out.front());
  REQUIRE(touch != nullptr);
  CHECK(touch->action == TOUCH_ACTION_UP);
  CHECK(touch->x == 7U);
  CHECK(touch->y == 9U);
  CHECK(std::holds_alternative<StopMirror>(step.out.back()));
  CHECK_FALSE(step.state.pressed);
}

TEST_CASE("MirrorUpdate: a display change during a drag ends the touch") {
  const MirrorState state =
      pointer(runningState(), TOUCH_ACTION_DOWN, 7U, 9U).state;
  const Step step = MirrorUpdate::apply(state, DisplayChosen{4U});
  REQUIRE(step.out.size() == 3U);
  const Touch* const touch = touchOf(step.out[0]);
  REQUIRE(touch != nullptr);
  CHECK(touch->action == TOUCH_ACTION_UP);
  CHECK(std::holds_alternative<StopMirror>(step.out[1]));
  const auto* const start = std::get_if<StartMirror>(&step.out[2]);
  REQUIRE(start != nullptr);
  CHECK(start->request.displayId == 4U);
  CHECK(start->request.ticket == step.state.ticket);
  CHECK(step.state.ticket != state.ticket);
  CHECK_FALSE(step.state.pressed);
}

TEST_CASE("MirrorUpdate: another display while idle only sets it") {
  const Step step = MirrorUpdate::apply(chosenState(), DisplayChosen{4U});
  CHECK(step.out.empty());
  CHECK(step.state.displayId == 4U);
}

TEST_CASE("MirrorUpdate: a new video size during a drag ends the touch") {
  // The point (400, 800) of 800x1600 is (600, 400) of 1200x800.
  const MirrorState state =
      pointer(runningState(), TOUCH_ACTION_DOWN, 400U, 800U).state;
  const Step step = MirrorUpdate::apply(
      state, FromMirror{VideoSized{state.ticket, 1200U, 800U}});
  REQUIRE(step.out.size() == 1U);
  const Touch* const touch = touchOf(step.out.front());
  REQUIRE(touch != nullptr);
  CHECK(touch->action == TOUCH_ACTION_UP);
  CHECK(touch->x == 600U);
  CHECK(touch->y == 400U);
  CHECK(touch->videoWidth == 1200U);
  CHECK(touch->videoHeight == 800U);
  CHECK_FALSE(step.state.pressed);
  CHECK(step.state.videoWidth == 1200U);
  CHECK(step.state.videoHeight == 800U);
}

TEST_CASE("MirrorUpdate: a new video size with no touch sends nothing") {
  const MirrorState state = runningState();
  const Step step = MirrorUpdate::apply(
      state, FromMirror{VideoSized{state.ticket, 1200U, 800U}});
  CHECK(step.out.empty());
  CHECK(step.state.videoWidth == 1200U);
}

TEST_CASE("MirrorUpdate: a mirror that ends during a drag sends nothing") {
  const MirrorState state =
      pointer(runningState(), TOUCH_ACTION_DOWN, 7U, 9U).state;
  const Step step = MirrorUpdate::apply(
      state, FromMirror{Stopped{state.ticket,
                                base::Error{base::ERROR_CODE_IO, "gone"}}});
  CHECK(step.out.empty());
  CHECK_FALSE(step.state.pressed);
}

TEST_CASE("MirrorUpdate: the wheel goes with the video size") {
  const Step step =
      MirrorUpdate::apply(runningState(), Wheel{10U, 20U, 0.0F, -1.0F});
  REQUIRE(step.out.size() == 1U);
  const auto* const send = std::get_if<SendControl>(&step.out.front());
  REQUIRE(send != nullptr);
  const auto* const scroll = std::get_if<Scroll>(&send->message);
  REQUIRE(scroll != nullptr);
  CHECK(scroll->x == 10U);
  CHECK(scroll->videoWidth == 800U);
  CHECK(scroll->dy == -1.0F);
}

TEST_CASE("MirrorUpdate: keys and text go only when the keyboard is on") {
  const Key key{KEY_ACTION_DOWN, 29U, 0U};
  CHECK(MirrorUpdate::apply(runningState(), key).out.size() == 1U);
  CHECK(MirrorUpdate::apply(runningState(), TextTyped{"a"}).out.size() == 1U);
  CHECK(MirrorUpdate::apply(runningState(), TextTyped{""}).out.empty());

  const MirrorState off =
      MirrorUpdate::apply(runningState(), KeyboardToggled{}).state;
  CHECK_FALSE(off.keyboardOn);
  CHECK(MirrorUpdate::apply(off, key).out.empty());
  CHECK(MirrorUpdate::apply(off, TextTyped{"a"}).out.empty());
  CHECK(MirrorUpdate::apply(chosenState(), key).out.empty());
}

TEST_CASE("MirrorUpdate: a button of the device is a key down and up") {
  const struct {
    NavButton button;
    uint32_t keycode;
  } cases[] = {
      {NAV_BUTTON_BACK, 4U}, {NAV_BUTTON_HOME, 3U}, {NAV_BUTTON_RECENTS, 187U}};
  for (const auto& one : cases) {
    const Step step =
        MirrorUpdate::apply(runningState(), NavPressed{one.button});
    REQUIRE(step.out.size() == 2U);
    const auto* const down = std::get_if<SendControl>(&step.out[0]);
    const auto* const up = std::get_if<SendControl>(&step.out[1]);
    REQUIRE(down != nullptr);
    REQUIRE(up != nullptr);
    const auto* const downKey = std::get_if<InjectKeycode>(&down->message);
    const auto* const upKey = std::get_if<InjectKeycode>(&up->message);
    REQUIRE(downKey != nullptr);
    REQUIRE(upKey != nullptr);
    CHECK(downKey->keycode == one.keycode);
    CHECK(downKey->action == KEY_ACTION_DOWN);
    CHECK(upKey->action == KEY_ACTION_UP);
  }
  CHECK(MirrorUpdate::apply(chosenState(), NavPressed{NAV_BUTTON_HOME})
            .out.empty());
}

TEST_CASE("MirrorUpdate: the devices are kept, and a gone device is dropped") {
  MirrorState state = chosenState();
  state = MirrorUpdate::apply(std::move(state),
                              DevicesChanged{ports::DeviceSnapshot{
                                  {{"R2", ports::DEVICE_STATUS_READY}}, {}}})
              .state;
  CHECK_FALSE(state.chosen);
  CHECK(state.devices.size() == 1U);
}

TEST_CASE(
    "MirrorUpdate: a device that goes while it is mirrored stays chosen") {
  MirrorState state = runningState();
  state = MirrorUpdate::apply(std::move(state),
                              DevicesChanged{ports::DeviceSnapshot{{}, {}}})
              .state;
  CHECK(state.chosen == "R1");
}

TEST_CASE("MirrorUpdate: the panel button switches the panel") {
  MirrorState state = MirrorUpdate::apply(MirrorState{}, PanelToggled{}).state;
  CHECK(state.panelOpen);
  state = MirrorUpdate::apply(std::move(state), PanelToggled{}).state;
  CHECK_FALSE(state.panelOpen);
}

TEST_CASE("MirrorUpdate: a plugin key goes to the device, keyboard off too") {
  MirrorState state = runningState();
  state.keyboardOn = false;
  const Step step = MirrorUpdate::apply(state, PluginKey{KEY_ACTION_UP, 24U});
  REQUIRE(step.out.size() == 1U);
  const auto* const send = std::get_if<SendControl>(&step.out[0]);
  REQUIRE(send != nullptr);
  const auto* const key = std::get_if<InjectKeycode>(&send->message);
  REQUIRE(key != nullptr);
  CHECK(key->action == KEY_ACTION_UP);
  CHECK(key->keycode == 24U);
}

TEST_CASE("MirrorUpdate: plugin messages are dropped with no mirror") {
  const MirrorState idle = chosenState();
  CHECK(MirrorUpdate::apply(idle, PluginKey{KEY_ACTION_DOWN, 4U}).out.empty());
  CHECK(MirrorUpdate::apply(idle, PluginText{"a"}).out.empty());
  CHECK(MirrorUpdate::apply(idle, PluginShell{"ls"}).out.empty());
  CHECK(
      MirrorUpdate::apply(idle, PluginTouch{TOUCH_ACTION_DOWN, 0.5F, 0.5F, 0U})
          .out.empty());
}

TEST_CASE("MirrorUpdate: a plugin text goes to the device") {
  const Step step = MirrorUpdate::apply(runningState(), PluginText{"hi"});
  REQUIRE(step.out.size() == 1U);
  const auto* const send = std::get_if<SendControl>(&step.out[0]);
  REQUIRE(send != nullptr);
  const auto* const text = std::get_if<InjectText>(&send->message);
  REQUIRE(text != nullptr);
  CHECK(text->utf8 == "hi");
  CHECK(MirrorUpdate::apply(runningState(), PluginText{""}).out.empty());
}

TEST_CASE("MirrorUpdate: a plugin touch is in pixels of the video") {
  // The video is 800 x 1600.
  const Step step = MirrorUpdate::apply(
      runningState(), PluginTouch{TOUCH_ACTION_DOWN, 0.25F, 0.5F, 3U});
  REQUIRE(step.out.size() == 1U);
  const Touch* const touch = touchOf(step.out[0]);
  REQUIRE(touch != nullptr);
  CHECK(touch->x == 200U);
  CHECK(touch->y == 800U);
  CHECK(touch->videoWidth == 800U);
  CHECK(touch->videoHeight == 1600U);
  CHECK(touch->pointerId == 3U);
  // The mouse's finger is not touched by it.
  CHECK(step.state.pressed == std::nullopt);
}

TEST_CASE("MirrorUpdate: a plugin touch at the far edge is the last pixel") {
  const Step step = MirrorUpdate::apply(
      runningState(), PluginTouch{TOUCH_ACTION_UP, 1.0F, 2.0F, 0U});
  const Touch* const touch = touchOf(step.out.at(0U));
  REQUIRE(touch != nullptr);
  CHECK(touch->x == 799U);
  CHECK(touch->y == 1599U);
  CHECK(touch->action == TOUCH_ACTION_UP);
}

TEST_CASE("MirrorUpdate: a plugin shell goes to the mirror's device") {
  const Step step =
      MirrorUpdate::apply(runningState(), PluginShell{"printf a > /x"});
  const auto* const shell = firstOf<RunShell>(step);
  REQUIRE(shell != nullptr);
  CHECK(shell->serial == "R1");
  CHECK(shell->command == "printf a > /x");
}

TEST_CASE("MirrorUpdate: a plugin exec goes to the mirror's device, with its ticket") {
  const Step step = MirrorUpdate::apply(runningState(), PluginExec{7U, "getprop a"});
  const auto* const exec = firstOf<RunExec>(step);
  REQUIRE(exec != nullptr);
  CHECK(exec->serial == "R1");
  CHECK(exec->command == "getprop a");
  CHECK(exec->ticket == 7U);
}

TEST_CASE("MirrorUpdate: a plugin exec with no mirror is answered: no device") {
  for (const MirrorState& state : {chosenState(), MirrorState{}}) {
    const Step step = MirrorUpdate::apply(state, PluginExec{3U, "ls"});
    REQUIRE(step.out.size() == 1U);
    const auto* const report = firstOf<ReportExec>(step);
    REQUIRE(report != nullptr);
    CHECK(report->done.ticket == 3U);
    CHECK(report->done.status == SHELL_STATUS_NO_DEVICE);
  }
  const Step empty = MirrorUpdate::apply(runningState(), PluginExec{4U, ""});
  const auto* const report = firstOf<ReportExec>(empty);
  REQUIRE(report != nullptr);
  CHECK(report->done.status == SHELL_STATUS_NO_DEVICE);
}

TEST_CASE("MirrorUpdate: the answer of a command is reported, whatever the mirror") {
  // Its ticket is the command's: it is not the mirror's, and is not dropped.
  MirrorState state = runningState();
  const Step step = MirrorUpdate::apply(
      state, FromMirror{ShellDone{999U, SHELL_STATUS_OK, "out"}});
  const auto* const report = firstOf<ReportExec>(step);
  REQUIRE(report != nullptr);
  CHECK(report->done.ticket == 999U);
  CHECK(report->done.output == "out");
  CHECK(MirrorUpdate::isActive(step.state));
}

TEST_CASE("MirrorUpdate: Retry asks the devices again") {
  const Step step = MirrorUpdate::apply(MirrorState{}, RetryPressed{});
  CHECK(firstOf<RetryDevices>(step) != nullptr);
}

TEST_CASE("MirrorUpdate: canStart and isActive follow the phase") {
  CHECK_FALSE(MirrorUpdate::canStart(withDevice()));
  CHECK(MirrorUpdate::canStart(chosenState()));
  CHECK_FALSE(MirrorUpdate::canStart(runningState()));
  CHECK(MirrorUpdate::isActive(runningState()));
  CHECK_FALSE(MirrorUpdate::isActive(chosenState()));
}

}  // namespace iv::scrcpy
