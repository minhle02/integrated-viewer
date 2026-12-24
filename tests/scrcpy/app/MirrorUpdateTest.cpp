#include <array>
#include <catch2/catch_test_macros.hpp>
#include <memory>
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

namespace {

// The answer to the last list asked for, with these displays. The first has
// a name, as the built-in screen has.
MirrorState listed(MirrorState i_state, const std::vector<uint32_t>& i_ids) {
  std::vector<Display> displays;
  displays.reserve(i_ids.size());
  for (const uint32_t id : i_ids) {
    displays.push_back({id, 1080U, 1920U, std::nullopt});
  }
  const uint64_t ticket = i_state.listTicket;
  return MirrorUpdate::apply(
             std::move(i_state),
             FromMirror{DisplaysListed{ticket, std::move(displays), {}}})
      .state;
}

// The devices, with R1 ready or gone.
MirrorState devices(MirrorState i_state, const bool i_ready) {
  ports::DeviceSnapshot snapshot;
  if (i_ready) {
    snapshot.devices = {{"R1", ports::DEVICE_STATUS_READY},
                        {"R3", ports::DEVICE_STATUS_READY}};
  } else {
    snapshot.devices = {{"R3", ports::DEVICE_STATUS_READY}};
  }
  return MirrorUpdate::apply(std::move(i_state), DevicesChanged{snapshot})
      .state;
}

MirrorState second() {
  MirrorState state{.displayId = std::nullopt, .takesBuiltIn = false};
  return devices(std::move(state), true);
}

}  // namespace

TEST_CASE("MirrorUpdate: a new device gives display 0, or none without it") {
  const Step first =
      MirrorUpdate::apply(devices(MirrorState{}, true), DeviceChosen{"R1"});
  CHECK(first.state.displayId == std::optional<uint32_t>(0U));
  CHECK(first.state.displayOf == std::optional<std::string>("R1"));
  const Step other = MirrorUpdate::apply(second(), DeviceChosen{"R1"});
  CHECK_FALSE(other.state.displayId.has_value());
  CHECK(firstOf<ListDisplays>(other) != nullptr);
}

TEST_CASE(
    "MirrorUpdate: a list without display 0 gives the built-in display, only "
    "to a mirror that takes it") {
  MirrorState first =
      MirrorUpdate::apply(devices(MirrorState{}, true), DeviceChosen{"R1"})
          .state;
  first = listed(std::move(first), {4U, 2U});
  CHECK(first.displayId == std::optional<uint32_t>(4U));
  MirrorState other = MirrorUpdate::apply(second(), DeviceChosen{"R1"}).state;
  other = listed(std::move(other), {4U, 2U});
  CHECK_FALSE(other.displayId.has_value());
}

TEST_CASE(
    "MirrorUpdate: the same device back keeps its display, another does "
    "not") {
  MirrorState state = MirrorUpdate::apply(second(), DeviceChosen{"R1"}).state;
  state = listed(std::move(state), {0U, 2U});
  state = MirrorUpdate::apply(std::move(state), DisplayChosen{2U}).state;
  // The device goes away, and comes back with display 0 only, at first.
  state = devices(std::move(state), false);
  CHECK_FALSE(state.chosen.has_value());
  CHECK(state.displayId == std::optional<uint32_t>(2U));
  state = devices(std::move(state), true);
  state = MirrorUpdate::apply(std::move(state), DeviceChosen{"R1"}).state;
  state = listed(std::move(state), {0U});
  CHECK(state.displayId == std::optional<uint32_t>(2U));
  CHECK_FALSE(MirrorUpdate::canStart(state));
  // Another device is new to the mirror.
  state = MirrorUpdate::apply(std::move(state), DeviceChosen{"R3"}).state;
  CHECK_FALSE(state.displayId.has_value());
}

TEST_CASE("MirrorUpdate: the first mirror goes back to its display too") {
  MirrorState state =
      MirrorUpdate::apply(devices(MirrorState{}, true), DeviceChosen{"R1"})
          .state;
  state = listed(std::move(state), {0U, 2U});
  state = MirrorUpdate::apply(std::move(state), DisplayChosen{2U}).state;
  state = devices(std::move(state), false);
  state = devices(std::move(state), true);
  state = MirrorUpdate::apply(std::move(state), DeviceChosen{"R1"}).state;
  // No display 2 yet: it is not swapped for the built-in display.
  state = listed(std::move(state), {0U});
  CHECK(state.displayId == std::optional<uint32_t>(2U));
}

TEST_CASE(
    "MirrorUpdate: a display that the user picked stays when a list comes") {
  MirrorState state =
      MirrorUpdate::apply(devices(MirrorState{}, true), DeviceChosen{"R1"})
          .state;
  state = MirrorUpdate::apply(std::move(state), DisplayChosen{7U}).state;
  state = listed(std::move(state), {0U, 2U});
  CHECK(state.displayId == std::optional<uint32_t>(7U));
  CHECK(MirrorUpdate::startBlock(state) ==
        "This display is not on the device now");
}

TEST_CASE("MirrorUpdate: Start needs a display that the device has") {
  // Before any list, display 0 can start, as before.
  const MirrorState fresh =
      MirrorUpdate::apply(devices(MirrorState{}, true), DeviceChosen{"R1"})
          .state;
  CHECK(MirrorUpdate::canStart(fresh));
  // No display.
  MirrorState none = MirrorUpdate::apply(second(), DeviceChosen{"R1"}).state;
  none = listed(std::move(none), {0U});
  CHECK_FALSE(MirrorUpdate::canStart(none));
  CHECK(MirrorUpdate::startBlock(none) == "Choose a display first");
  const Step start = MirrorUpdate::apply(none, StartPressed{});
  CHECK(start.out.empty());
  CHECK(std::holds_alternative<MirrorIdle>(start.state.phase));
  // A pick, even of a display that another mirror shows, can start.
  none = MirrorUpdate::apply(std::move(none), DisplayChosen{0U}).state;
  CHECK(MirrorUpdate::canStart(none));
}

TEST_CASE(
    "MirrorUpdate: DisplaysAsked reads the list again, and keeps the display") {
  MirrorState state = MirrorUpdate::apply(second(), DeviceChosen{"R1"}).state;
  state = MirrorUpdate::apply(std::move(state), DisplayChosen{2U}).state;
  state = listed(std::move(state), {0U});
  const uint64_t asked = state.listTicket;
  const Step step = MirrorUpdate::apply(std::move(state), DisplaysAsked{});
  const auto* const list = firstOf<ListDisplays>(step);
  REQUIRE(list != nullptr);
  CHECK(list->ticket == asked + 1U);
  CHECK(step.state.displayId == std::optional<uint32_t>(2U));
  // The list stays until the new one comes, so Start does not flicker.
  CHECK(step.state.displays.size() == 1U);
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
  REQUIRE(step.out.size() == 3U);
  const Touch* const touch = touchOf(step.out.front());
  REQUIRE(touch != nullptr);
  CHECK(touch->action == TOUCH_ACTION_UP);
  CHECK(touch->x == 7U);
  CHECK(touch->y == 9U);
  // The plugins' streams are of the mirror that ends.
  CHECK(std::holds_alternative<EndDeviceWork>(step.out[1]));
  CHECK(std::holds_alternative<StopMirror>(step.out.back()));
  CHECK_FALSE(step.state.pressed);
}

TEST_CASE("MirrorUpdate: a display change during a drag ends the touch") {
  const MirrorState state =
      pointer(runningState(), TOUCH_ACTION_DOWN, 7U, 9U).state;
  const Step step = MirrorUpdate::apply(state, DisplayChosen{4U});
  REQUIRE(step.out.size() == 4U);
  const Touch* const touch = touchOf(step.out[0]);
  REQUIRE(touch != nullptr);
  CHECK(touch->action == TOUCH_ACTION_UP);
  CHECK(std::holds_alternative<EndDeviceWork>(step.out[1]));
  CHECK(std::holds_alternative<StopMirror>(step.out[2]));
  const auto* const start = std::get_if<StartMirror>(&step.out[3]);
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
  // No touch: only the plugins' streams end.
  REQUIRE(step.out.size() == 1U);
  CHECK(std::holds_alternative<EndDeviceWork>(step.out.front()));
  CHECK_FALSE(step.state.pressed);
}

TEST_CASE("MirrorUpdate: the swipe button works only while a mirror runs") {
  const Step idle = MirrorUpdate::apply(chosenState(), SwipeToggled{});
  CHECK_FALSE(idle.state.swipeArmed);
  const Step on = MirrorUpdate::apply(runningState(), SwipeToggled{});
  CHECK(on.state.swipeArmed);
  CHECK(MirrorUpdate::swipeOn(on.state));
  CHECK(on.out.empty());
  // Pressed again before a drag: no swipe.
  const Step off = MirrorUpdate::apply(on.state, SwipeToggled{});
  CHECK_FALSE(off.state.swipeArmed);
  CHECK_FALSE(MirrorUpdate::swipeOn(off.state));
}

TEST_CASE("MirrorUpdate: a swipe waits for the drag to tell its direction") {
  const MirrorState armed =
      MirrorUpdate::apply(runningState(), SwipeToggled{}).state;
  const Step down = pointer(armed, TOUCH_ACTION_DOWN, 400U, 800U);
  CHECK(down.out.empty());
  CHECK_FALSE(down.state.swipeArmed);
  CHECK(down.state.swipe);
  CHECK_FALSE(down.state.pressed);
  CHECK(MirrorUpdate::swipeOn(down.state));
  // 15 pixels: less than 1 in 100 of 1600.
  const Step near = pointer(down.state, TOUCH_ACTION_MOVE, 400U, 815U);
  CHECK(near.out.empty());
  // A second press means nothing, and the button cannot end it.
  CHECK(pointer(near.state, TOUCH_ACTION_DOWN, 1U, 1U).out.empty());
  CHECK(MirrorUpdate::apply(near.state, SwipeToggled{}).state.swipe);
}

TEST_CASE("MirrorUpdate: a swipe down puts three fingers in a row") {
  MirrorState state = MirrorUpdate::apply(runningState(), SwipeToggled{}).state;
  state = pointer(std::move(state), TOUCH_ACTION_DOWN, 400U, 800U).state;
  const Step moved = pointer(state, TOUCH_ACTION_MOVE, 400U, 820U);
  // Three DOWN at the press, then three MOVE at the mouse.
  REQUIRE(moved.out.size() == 6U);
  const std::array<uint32_t, 3> xs = {300U, 400U, 500U};
  for (size_t index = 0U; index < 3U; ++index) {
    const Touch* const down = touchOf(moved.out[index]);
    REQUIRE(down != nullptr);
    CHECK(down->action == TOUCH_ACTION_DOWN);
    CHECK(down->pointerId == POINTER_ID_SWIPE + index);
    CHECK(down->x == xs[index]);
    CHECK(down->y == 800U);
    CHECK(down->videoWidth == 800U);
    CHECK(down->videoHeight == 1600U);
    const Touch* const move = touchOf(moved.out[3U + index]);
    REQUIRE(move != nullptr);
    CHECK(move->action == TOUCH_ACTION_MOVE);
    CHECK(move->pointerId == POINTER_ID_SWIPE + index);
    CHECK(move->x == xs[index]);
    CHECK(move->y == 820U);
  }
  // The line stays a row, also if the drag turns.
  const Step turned = pointer(moved.state, TOUCH_ACTION_MOVE, 450U, 830U);
  REQUIRE(turned.out.size() == 3U);
  CHECK(touchOf(turned.out[0])->x == 350U);
  CHECK(touchOf(turned.out[2])->x == 550U);
  CHECK(touchOf(turned.out[2])->y == 830U);
  const Step up = pointer(turned.state, TOUCH_ACTION_UP, 450U, 900U);
  REQUIRE(up.out.size() == 3U);
  for (size_t index = 0U; index < 3U; ++index) {
    CHECK(touchOf(up.out[index])->action == TOUCH_ACTION_UP);
    CHECK(touchOf(up.out[index])->pointerId == POINTER_ID_SWIPE + index);
    CHECK(touchOf(up.out[index])->y == 900U);
  }
  CHECK_FALSE(up.state.swipe);
  CHECK_FALSE(MirrorUpdate::swipeOn(up.state));
  // One swipe only: the next press is one finger again.
  const Step next = pointer(up.state, TOUCH_ACTION_DOWN, 10U, 10U);
  REQUIRE(next.out.size() == 1U);
  CHECK(touchOf(next.out[0])->pointerId == POINTER_ID_GENERIC_FINGER);
}

TEST_CASE("MirrorUpdate: a swipe to a side puts three fingers in a column") {
  MirrorState state = MirrorUpdate::apply(runningState(), SwipeToggled{}).state;
  state = pointer(std::move(state), TOUCH_ACTION_DOWN, 400U, 800U).state;
  const Step moved = pointer(state, TOUCH_ACTION_MOVE, 380U, 800U);
  REQUIRE(moved.out.size() == 6U);
  const std::array<uint32_t, 3> ys = {700U, 800U, 900U};
  for (size_t index = 0U; index < 3U; ++index) {
    CHECK(touchOf(moved.out[index])->x == 400U);
    CHECK(touchOf(moved.out[index])->y == ys[index]);
    CHECK(touchOf(moved.out[3U + index])->x == 380U);
  }
}

TEST_CASE("MirrorUpdate: a swipe at an edge keeps each finger on the picture") {
  MirrorState state = MirrorUpdate::apply(runningState(), SwipeToggled{}).state;
  state = pointer(std::move(state), TOUCH_ACTION_DOWN, 30U, 0U).state;
  const Step moved = pointer(state, TOUCH_ACTION_MOVE, 30U, 40U);
  REQUIRE(moved.out.size() == 6U);
  CHECK(touchOf(moved.out[0])->x == 0U);
  CHECK(touchOf(moved.out[1])->x == 100U);
  CHECK(touchOf(moved.out[2])->x == 200U);
}

TEST_CASE("MirrorUpdate: a release with no drag is a tap of three fingers") {
  MirrorState state = MirrorUpdate::apply(runningState(), SwipeToggled{}).state;
  state = pointer(std::move(state), TOUCH_ACTION_DOWN, 400U, 800U).state;
  const Step up = pointer(state, TOUCH_ACTION_UP, 402U, 801U);
  REQUIRE(up.out.size() == 6U);
  CHECK(touchOf(up.out[0])->action == TOUCH_ACTION_DOWN);
  CHECK(touchOf(up.out[0])->x == 300U);
  CHECK(touchOf(up.out[2])->x == 500U);
  CHECK(touchOf(up.out[3])->action == TOUCH_ACTION_UP);
  CHECK(touchOf(up.out[3])->x == 302U);
  CHECK(touchOf(up.out[3])->y == 801U);
  CHECK_FALSE(up.state.swipe);
}

TEST_CASE("MirrorUpdate: Stop during a swipe lifts the three fingers") {
  MirrorState state = MirrorUpdate::apply(runningState(), SwipeToggled{}).state;
  state = pointer(std::move(state), TOUCH_ACTION_DOWN, 400U, 800U).state;
  state = pointer(std::move(state), TOUCH_ACTION_MOVE, 400U, 850U).state;
  const Step step = MirrorUpdate::apply(state, StopPressed{});
  REQUIRE(step.out.size() == 5U);  // three fingers, EndDeviceWork, StopMirror
  for (size_t index = 0U; index < 3U; ++index) {
    CHECK(touchOf(step.out[index])->action == TOUCH_ACTION_UP);
    CHECK(touchOf(step.out[index])->y == 850U);
  }
  CHECK(std::holds_alternative<StopMirror>(step.out.back()));
  CHECK_FALSE(step.state.swipe);
}

TEST_CASE("MirrorUpdate: Stop before the drag of a swipe sends no finger") {
  MirrorState state = MirrorUpdate::apply(runningState(), SwipeToggled{}).state;
  const Step armed = MirrorUpdate::apply(state, StopPressed{});
  REQUIRE(armed.out.size() == 2U);  // EndDeviceWork, StopMirror
  CHECK_FALSE(armed.state.swipeArmed);
  state = pointer(std::move(state), TOUCH_ACTION_DOWN, 400U, 800U).state;
  const Step held = MirrorUpdate::apply(state, StopPressed{});
  REQUIRE(held.out.size() == 2U);
  CHECK(std::holds_alternative<EndDeviceWork>(held.out.front()));
  CHECK(std::holds_alternative<StopMirror>(held.out.back()));
  CHECK_FALSE(held.state.swipe);
}

TEST_CASE("MirrorUpdate: a new video size lifts the fingers of a swipe") {
  // The fingers (300|400|500, 850) of 800x1600 are (450|600|750, 425) of
  // 1200x800.
  MirrorState state = MirrorUpdate::apply(runningState(), SwipeToggled{}).state;
  state = pointer(std::move(state), TOUCH_ACTION_DOWN, 400U, 800U).state;
  state = pointer(std::move(state), TOUCH_ACTION_MOVE, 400U, 850U).state;
  const Step step = MirrorUpdate::apply(
      state, FromMirror{VideoSized{state.ticket, 1200U, 800U}});
  REQUIRE(step.out.size() == 3U);
  const std::array<uint32_t, 3> xs = {450U, 600U, 750U};
  for (size_t index = 0U; index < 3U; ++index) {
    const Touch* const touch = touchOf(step.out[index]);
    REQUIRE(touch != nullptr);
    CHECK(touch->action == TOUCH_ACTION_UP);
    CHECK(touch->x == xs[index]);
    CHECK(touch->y == 425U);
    CHECK(touch->videoWidth == 1200U);
  }
  CHECK_FALSE(step.state.swipe);
}

TEST_CASE("MirrorUpdate: a rotation or the end of the mirror ends the swipe") {
  const MirrorState armed =
      MirrorUpdate::apply(runningState(), SwipeToggled{}).state;
  const Step rotated = MirrorUpdate::apply(
      armed, FromMirror{VideoSized{armed.ticket, 1600U, 800U}});
  CHECK(rotated.out.empty());
  CHECK_FALSE(rotated.state.swipeArmed);
  const Step ended = MirrorUpdate::apply(
      armed, FromMirror{Stopped{armed.ticket,
                                base::Error{base::ERROR_CODE_IO, "gone"}}});
  REQUIRE(ended.out.size() == 1U);  // the streams end: no finger
  CHECK(std::holds_alternative<EndDeviceWork>(ended.out.front()));
  CHECK_FALSE(ended.state.swipeArmed);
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
  CHECK(touch->pointerId == POINTER_ID_PLUGIN + 3U);
  // The mouse's finger is not touched by it.
  CHECK(step.state.pressed == std::nullopt);
}

TEST_CASE("MirrorUpdate: the overlay button shows and hides the overlay") {
  MirrorState state = runningState();
  CHECK(state.overlayShown);
  Step step = MirrorUpdate::apply(std::move(state), OverlayToggled{});
  CHECK_FALSE(step.state.overlayShown);
  CHECK(step.out.empty());
  step = MirrorUpdate::apply(std::move(step.state), OverlayToggled{});
  CHECK(step.state.overlayShown);
}

TEST_CASE(
    "MirrorUpdate: the display size is the listed one, turned as the video") {
  MirrorState state = runningState();
  state.displays = {{0U, 1080U, 2160U, "Built-in Screen"},
                    {2U, 1920U, 1080U, std::nullopt}};
  state.displayId = 0U;
  state.videoWidth = 400U;
  state.videoHeight = 800U;
  CHECK(MirrorUpdate::displaySize(state) == VideoSize{1080U, 2160U});
  // The device turned: the video is wide now.
  state.videoWidth = 800U;
  state.videoHeight = 400U;
  CHECK(MirrorUpdate::displaySize(state) == VideoSize{2160U, 1080U});
  state.displayId = 2U;
  CHECK(MirrorUpdate::displaySize(state) == VideoSize{1920U, 1080U});
  // A display with no size in the list, or none listed: the video size.
  state.displayId = 7U;
  CHECK(MirrorUpdate::displaySize(state) == VideoSize{800U, 400U});
  state.displays = {{7U, 0U, 0U, std::nullopt}};
  CHECK(MirrorUpdate::displaySize(state) == VideoSize{800U, 400U});
  // No picture yet.
  state.videoWidth = 0U;
  CHECK(MirrorUpdate::displaySize(state) == VideoSize{});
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

TEST_CASE(
    "MirrorUpdate: a plugin exec goes to the mirror's device, with its "
    "ticket") {
  const Step step = MirrorUpdate::apply(
      runningState(),
      PluginExec{7U, "getprop a", std::chrono::milliseconds(1500)});
  const auto* const exec = firstOf<RunExec>(step);
  REQUIRE(exec != nullptr);
  CHECK(exec->serial == "R1");
  CHECK(exec->command == "getprop a");
  CHECK(exec->ticket == 7U);
  CHECK(exec->time == std::chrono::milliseconds(1500));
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

TEST_CASE("MirrorUpdate: a plugin's stream opens on the mirror's device") {
  const auto stream = std::make_shared<MirrorStream>();
  const StreamTarget target{STREAM_KIND_TCP, {}, 8080U};
  const Step step =
      MirrorUpdate::apply(runningState(), PluginOpenStream{stream, target});
  REQUIRE(step.out.size() == 1U);
  const auto* const open = firstOf<OpenStream>(step);
  REQUIRE(open != nullptr);
  CHECK(open->serial == "R1");
  CHECK(open->stream == stream);
  CHECK(open->target == target);
}

TEST_CASE("MirrorUpdate: a plugin's stream with no mirror is refused") {
  for (const MirrorState& state : {chosenState(), MirrorState{}}) {
    const auto stream = std::make_shared<MirrorStream>();
    const Step step = MirrorUpdate::apply(
        state, PluginOpenStream{stream, {STREAM_KIND_PROCESS, "ls", 0U}});
    REQUIRE(step.out.size() == 1U);
    const auto* const refuse = firstOf<RefuseStream>(step);
    REQUIRE(refuse != nullptr);
    CHECK(refuse->stream == stream);
  }
}

TEST_CASE("MirrorUpdate: a plugin's copy goes to the device of the mirror") {
  const auto push = std::make_shared<MirrorPush>();
  const auto data = base::MemorySource::ofText("ELF");
  const Step step = MirrorUpdate::apply(
      runningState(), PluginPush{push, data, "/data/local/tmp/t", 0755U});
  REQUIRE(step.out.size() == 1U);
  const auto* const run = firstOf<RunPush>(step);
  REQUIRE(run != nullptr);
  CHECK(run->serial == "R1");
  CHECK(run->push == push);
  CHECK(run->data == data);
  CHECK(run->path == "/data/local/tmp/t");
  CHECK(run->mode == 0755U);
}

TEST_CASE("MirrorUpdate: a plugin's copy with no mirror is refused") {
  for (const MirrorState& state : {chosenState(), MirrorState{}}) {
    const auto push = std::make_shared<MirrorPush>();
    const Step step = MirrorUpdate::apply(
        state, PluginPush{push, base::MemorySource::ofText("x"), "/x", 0644U});
    REQUIRE(step.out.size() == 1U);
    const auto* const refuse = firstOf<RefusePush>(step);
    REQUIRE(refuse != nullptr);
    CHECK(refuse->push == push);
  }
}

TEST_CASE("MirrorUpdate: a new mirror ends the streams of the old one") {
  const Step step = MirrorUpdate::apply(chosenState(), StartPressed{});
  REQUIRE(step.out.size() == 2U);
  CHECK(std::holds_alternative<EndDeviceWork>(step.out.front()));
}

TEST_CASE(
    "MirrorUpdate: the answer of a command is reported, whatever the mirror") {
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
