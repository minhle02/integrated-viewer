#include "iv/scrcpy/app/MirrorUpdate.h"

#include <algorithm>
#include <array>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "iv/mvu/Overloaded.h"
#include "iv/scrcpy/core/FingerLine.h"
#include "iv/scrcpy/core/Letterbox.h"

namespace iv::scrcpy {
namespace {

using Step = mvu::Step<MirrorState, MirrorCmd>;

// Android's key codes of the device's buttons.
constexpr uint32_t KEYCODE_HOME = 3U;
constexpr uint32_t KEYCODE_BACK = 4U;
constexpr uint32_t KEYCODE_APP_SWITCH = 187U;

uint32_t keycodeOf(const NavButton i_button) {
  switch (i_button) {
    case NAV_BUTTON_BACK:
      return KEYCODE_BACK;
    case NAV_BUTTON_HOME:
      return KEYCODE_HOME;
    case NAV_BUTTON_RECENTS:
    case NAV_BUTTON_MAX:
      break;
  }
  return KEYCODE_APP_SWITCH;
}

bool isRunning(const MirrorState& i_state) {
  return std::holds_alternative<MirrorRunning>(i_state.phase);
}

uint64_t ticketOf(const MirrorEvent& i_event) {
  return std::visit([](const auto& i_one) { return i_one.ticket; }, i_event);
}

// Whether the device of that serial can be mirrored.
bool isReady(const MirrorState& i_state, const std::string& i_serial) {
  return std::ranges::any_of(
      i_state.devices, [&i_serial](const ports::Device& i_device) {
        return i_device.serial == i_serial &&
               i_device.status == ports::DEVICE_STATUS_READY;
      });
}

using Fingers = std::array<VideoPoint, FingerLine::FINGERS>;

// Where the fingers of a swipe whose fingers are down are, with the mouse at
// i_at.
Fingers fingersOf(const SwipeTouch& i_swipe, const VideoPoint& i_at,
                  const VideoSize& i_size) {
  return FingerLine::fingers(i_at, i_swipe.step.value_or(VideoStep{}),
                             i_swipe.shift, i_size);
}

// A touch of each finger of a swipe, in a video of i_size.
void sendFingers(const Fingers& i_fingers, const TouchAction i_action,
                 const VideoSize& i_size, std::vector<MirrorCmd>& o_out) {
  for (size_t index = 0U; index < i_fingers.size(); ++index) {
    o_out.emplace_back(SendControl{
        Touch{i_action, i_fingers[index].x, i_fingers[index].y, i_size.width,
              i_size.height, POINTER_ID_SWIPE + index}});
  }
}

// The end of a touch that is down, at the point where it was, and of a swipe
// that was asked for.
std::vector<MirrorCmd> endTouch(MirrorState& o_state) {
  std::vector<MirrorCmd> out;
  const VideoSize size = MirrorUpdate::videoSize(o_state);
  if (o_state.pressed) {
    out.emplace_back(
        SendControl{Touch{TOUCH_ACTION_UP, o_state.pressed->x,
                          o_state.pressed->y, size.width, size.height}});
    o_state.pressed.reset();
  }
  if (o_state.swipe && o_state.swipe->step) {
    sendFingers(fingersOf(*o_state.swipe, o_state.swipe->at, size),
                TOUCH_ACTION_UP, size, out);
  }
  o_state.swipe.reset();
  o_state.swipeArmed = false;
  return out;
}

// Whether the list has that display.
bool hasDisplay(const std::vector<Display>& i_displays, const uint32_t i_id) {
  return std::ranges::any_of(i_displays, [i_id](const Display& i_display) {
    return i_display.id == i_id;
  });
}

// Asks for the displays of the device picked. The display picked stays.
void askForDisplays(MirrorState& o_state, std::vector<MirrorCmd>& o_out) {
  if (o_state.chosen) {
    ++o_state.listTicket;
    o_out.emplace_back(ListDisplays{*o_state.chosen, o_state.listTicket});
  }
}

Step startPressed(MirrorState i_state) {
  if (!i_state.chosen || !MirrorUpdate::canStart(i_state)) {
    return {std::move(i_state), {}};
  }
  ++i_state.ticket;
  i_state.phase = MirrorPushing{};
  // The size of the last mirror says nothing of the next one.
  i_state.videoWidth = 0U;
  i_state.videoHeight = 0U;
  MirrorRequest request;
  request.serial = *i_state.chosen;
  request.displayId = i_state.displayId.value_or(0U);
  request.ticket = i_state.ticket;
  // A stream is of the mirror that ran before.
  return {std::move(i_state),
          {EndDeviceWork{}, StartMirror{std::move(request)}}};
}

Step stopPressed(MirrorState i_state) {
  if (!MirrorUpdate::isActive(i_state)) {
    return {std::move(i_state), {}};
  }
  std::vector<MirrorCmd> out = endTouch(i_state);
  // The news of the mirror that ends no longer counts.
  ++i_state.ticket;
  i_state.phase = MirrorStopped{};
  out.emplace_back(EndDeviceWork{});
  out.emplace_back(StopMirror{});
  return {std::move(i_state), std::move(out)};
}

Step displayChosen(MirrorState i_state, const DisplayChosen& i_choice) {
  const bool changed = i_state.displayId != i_choice.id;
  i_state.displayId = i_choice.id;
  // A pick stays, for this device.
  i_state.displayKept = true;
  if (i_state.chosen) {
    i_state.displayOf = i_state.chosen;
  }
  if (!i_state.chosen || !MirrorUpdate::isActive(i_state) || !changed) {
    return {std::move(i_state), {}};
  }
  std::vector<MirrorCmd> out = endTouch(i_state);
  ++i_state.ticket;
  i_state.phase = MirrorPushing{};
  i_state.videoWidth = 0U;
  i_state.videoHeight = 0U;
  out.emplace_back(EndDeviceWork{});
  out.emplace_back(StopMirror{});
  MirrorRequest request;
  request.serial = *i_state.chosen;
  request.displayId = i_choice.id;
  request.ticket = i_state.ticket;
  out.emplace_back(StartMirror{std::move(request)});
  return {std::move(i_state), std::move(out)};
}

Step deviceChosen(MirrorState i_state, const DeviceChosen& i_choice) {
  if (MirrorUpdate::isActive(i_state) || !isReady(i_state, i_choice.serial)) {
    return {std::move(i_state), {}};
  }
  std::vector<MirrorCmd> out;
  if (i_state.chosen != i_choice.serial) {
    i_state.chosen = i_choice.serial;
    i_state.displays.clear();
    // The same device again keeps its display. A new one starts afresh.
    if (i_state.displayOf != i_choice.serial) {
      i_state.displayId =
          i_state.takesBuiltIn ? std::optional<uint32_t>(0U) : std::nullopt;
      i_state.displayOf = i_choice.serial;
      i_state.displayKept = false;
    }
    askForDisplays(i_state, out);
  }
  return {std::move(i_state), std::move(out)};
}

Step devicesChanged(MirrorState i_state, const DevicesChanged& i_changed) {
  i_state.devices = i_changed.snapshot.devices;
  i_state.devicesError = i_changed.snapshot.error;
  std::vector<MirrorCmd> out;
  // A device that is gone cannot stay picked, unless a mirror of it runs: that
  // ends by itself. Its display is kept for when it comes back.
  if (i_state.chosen && !MirrorUpdate::isActive(i_state) &&
      !isReady(i_state, *i_state.chosen) && !i_state.devicesError) {
    i_state.chosen.reset();
    i_state.displays.clear();
  }
  return {std::move(i_state), std::move(out)};
}

Step swipeToggled(MirrorState i_state) {
  // A swipe that is held goes on: the mouse cannot press the button then.
  if (!isRunning(i_state) || i_state.swipe) {
    return {std::move(i_state), {}};
  }
  i_state.swipeArmed = !i_state.swipeArmed;
  return {std::move(i_state), {}};
}

// The mouse during a swipe of three fingers. The fingers go down only when the
// drag tells its direction, on a line across it. A release before that is a
// tap of three fingers in a row.
Step swipePointer(MirrorState i_state, const Pointer& i_pointer) {
  if (i_pointer.action == TOUCH_ACTION_DOWN) {
    return {std::move(i_state), {}};  // it is down already
  }
  SwipeTouch& swipe = *i_state.swipe;
  const VideoSize size = MirrorUpdate::videoSize(i_state);
  const VideoPoint at{i_pointer.x, i_pointer.y};
  std::vector<MirrorCmd> out;
  if (!swipe.step) {
    const bool known = FingerLine::knowsDirection(swipe.from, at, size);
    if (!known && i_pointer.action == TOUCH_ACTION_MOVE) {
      swipe.at = at;
      return {std::move(i_state), {}};
    }
    swipe.step = FingerLine::across(swipe.from, known ? at : swipe.from);
    swipe.shift = FingerLine::fit(swipe.from, *swipe.step, size);
    sendFingers(fingersOf(swipe, swipe.from, size), TOUCH_ACTION_DOWN, size,
                out);
  }
  swipe.at = at;
  sendFingers(fingersOf(swipe, at, size), i_pointer.action, size, out);
  if (i_pointer.action == TOUCH_ACTION_UP) {
    i_state.swipe.reset();
  }
  return {std::move(i_state), std::move(out)};
}

Step pointer(MirrorState i_state, const Pointer& i_pointer) {
  if (!isRunning(i_state)) {
    return {std::move(i_state), {}};
  }
  if (i_state.swipe) {
    return swipePointer(std::move(i_state), i_pointer);
  }
  const bool down = i_pointer.action == TOUCH_ACTION_DOWN;
  if (down && !i_state.pressed && i_state.swipeArmed) {
    // The swipe asked for: it waits for the drag to tell its direction.
    const VideoPoint at{i_pointer.x, i_pointer.y};
    i_state.swipeArmed = false;
    i_state.swipe = SwipeTouch{.from = at, .at = at, .step = {}, .shift = {}};
    return {std::move(i_state), {}};
  }
  // One finger: a second press while one is down, and the end or a move of a
  // touch that is not down, mean nothing.
  if ((down && i_state.pressed) || (!down && !i_state.pressed)) {
    return {std::move(i_state), {}};
  }
  if (i_pointer.action == TOUCH_ACTION_UP) {
    i_state.pressed.reset();
  } else {
    i_state.pressed = VideoPoint{i_pointer.x, i_pointer.y};
  }
  const Touch touch{i_pointer.action, i_pointer.x, i_pointer.y,
                    i_state.videoWidth, i_state.videoHeight};
  return {std::move(i_state), {SendControl{touch}}};
}

Step wheel(MirrorState i_state, const Wheel& i_wheel) {
  if (!isRunning(i_state)) {
    return {std::move(i_state), {}};
  }
  Scroll scroll;
  scroll.x = i_wheel.x;
  scroll.y = i_wheel.y;
  scroll.videoWidth = i_state.videoWidth;
  scroll.videoHeight = i_state.videoHeight;
  scroll.dx = i_wheel.dx;
  scroll.dy = i_wheel.dy;
  return {std::move(i_state), {SendControl{scroll}}};
}

Step navPressed(MirrorState i_state, const NavPressed& i_nav) {
  if (!isRunning(i_state)) {
    return {std::move(i_state), {}};
  }
  const uint32_t keycode = keycodeOf(i_nav.button);
  return {std::move(i_state),
          {SendControl{InjectKeycode{KEY_ACTION_DOWN, keycode, 0U, 0U}},
           SendControl{InjectKeycode{KEY_ACTION_UP, keycode, 0U, 0U}}}};
}

// Pixels of a fraction from 0 to 1 of a side: the last pixel at most.
uint32_t pixelOf(const float i_fraction, const uint32_t i_side) {
  if (i_side == 0U) {
    return 0U;
  }
  const float clamped = std::clamp(i_fraction, 0.0F, 1.0F);
  const auto pixel =
      static_cast<uint32_t>(clamped * static_cast<float>(i_side));
  return std::min(pixel, i_side - 1U);
}

Step pluginTouch(MirrorState i_state, const PluginTouch& i_touch) {
  if (!isRunning(i_state) || i_state.videoWidth == 0U ||
      i_state.videoHeight == 0U) {
    return {std::move(i_state), {}};
  }
  Touch touch;
  touch.action = i_touch.action;
  touch.x = pixelOf(i_touch.x, i_state.videoWidth);
  touch.y = pixelOf(i_touch.y, i_state.videoHeight);
  touch.videoWidth = i_state.videoWidth;
  touch.videoHeight = i_state.videoHeight;
  // The mouse has the generic finger, and the plugins their own range.
  touch.pointerId = POINTER_ID_PLUGIN + i_touch.pointer;
  return {std::move(i_state), {SendControl{touch}}};
}

Step pluginShell(MirrorState i_state, const PluginShell& i_shell) {
  if (!isRunning(i_state) || !i_state.chosen || i_shell.command.empty()) {
    return {std::move(i_state), {}};
  }
  std::string serial = *i_state.chosen;
  return {std::move(i_state), {RunShell{std::move(serial), i_shell.command}}};
}

// A command that the plugin reads the output of. With no mirror, or no device,
// the answer is that there is none.
Step pluginExec(MirrorState i_state, const PluginExec& i_exec) {
  if (!isRunning(i_state) || !i_state.chosen || i_exec.command.empty()) {
    return {std::move(i_state),
            {ReportExec{{i_exec.ticket, SHELL_STATUS_NO_DEVICE, {}}}}};
  }
  std::string serial = *i_state.chosen;
  return {
      std::move(i_state),
      {RunExec{std::move(serial), i_exec.command, i_exec.ticket, i_exec.time}}};
}

Step pluginOpenStream(MirrorState i_state, const PluginOpenStream& i_open) {
  if (!isRunning(i_state) || !i_state.chosen) {
    return {std::move(i_state), {RefuseStream{i_open.stream}}};
  }
  std::string serial = *i_state.chosen;
  return {std::move(i_state),
          {OpenStream{std::move(serial), i_open.stream, i_open.target}}};
}

Step pluginPush(MirrorState i_state, const PluginPush& i_push) {
  if (!isRunning(i_state) || !i_state.chosen) {
    return {std::move(i_state), {RefusePush{i_push.push}}};
  }
  std::string serial = *i_state.chosen;
  return {std::move(i_state),
          {RunPush{std::move(serial), i_push.push, i_push.data, i_push.path,
                   i_push.mode}}};
}

// The news of the mirror asked for last.
Step fromMirror(MirrorState i_state, const MirrorEvent& i_event) {
  std::vector<MirrorCmd> out;
  if (const auto* const done = std::get_if<ShellDone>(&i_event)) {
    // Not about a mirror: its ticket is a command's.
    return {std::move(i_state), {ReportExec{*done}}};
  }
  if (const auto* const listed = std::get_if<DisplaysListed>(&i_event)) {
    if (listed->ticket == i_state.listTicket && !listed->error) {
      i_state.displays = listed->displays;
      // Only a display that came by default changes. The built-in screen is
      // first in the list.
      const bool known = i_state.displayId.has_value() &&
                         hasDisplay(i_state.displays, *i_state.displayId);
      if (!i_state.displayKept && i_state.takesBuiltIn && !known &&
          !i_state.displays.empty()) {
        i_state.displayId = i_state.displays.front().id;
      }
    }
    return {std::move(i_state), {}};
  }
  if (ticketOf(i_event) != i_state.ticket) {
    return {std::move(i_state), {}};  // an old mirror
  }
  if (const auto* const phase = std::get_if<PhaseChanged>(&i_event)) {
    if (MirrorUpdate::isActive(i_state) && !isRunning(i_state)) {
      if (phase->step == MIRROR_STEP_PUSHING) {
        i_state.phase = MirrorPushing{};
      } else {
        i_state.phase = MirrorStarting{};
      }
    }
  } else if (const auto* const started = std::get_if<Started>(&i_event)) {
    i_state.phase = MirrorRunning{started->deviceName};
    // A mirror ran on the display, so it stays for this device.
    i_state.displayKept = true;
    i_state.videoWidth = started->width;
    i_state.videoHeight = started->height;
  } else if (const auto* const sized = std::get_if<VideoSized>(&i_event)) {
    // The server ignores a touch with the old size, its end too: so the end is
    // sent now, with the new size, at the point scaled to it.
    const VideoSize now{sized->width, sized->height};
    const VideoSize old = MirrorUpdate::videoSize(i_state);
    if (i_state.pressed) {
      const VideoPoint at = Letterbox::scale(*i_state.pressed, old, now);
      out.emplace_back(SendControl{
          Touch{TOUCH_ACTION_UP, at.x, at.y, now.width, now.height}});
      i_state.pressed.reset();
    }
    if (i_state.swipe && i_state.swipe->step) {
      Fingers fingers = fingersOf(*i_state.swipe, i_state.swipe->at, old);
      for (VideoPoint& finger : fingers) {
        finger = Letterbox::scale(finger, old, now);
      }
      sendFingers(fingers, TOUCH_ACTION_UP, now, out);
    }
    // A swipe asked for across a rotation would go in a way the user did not
    // see.
    i_state.swipe.reset();
    i_state.swipeArmed = false;
    i_state.videoWidth = now.width;
    i_state.videoHeight = now.height;
  } else if (const auto* const stopped = std::get_if<Stopped>(&i_event)) {
    // The server is gone, so nothing is sent for a touch that is down.
    i_state.pressed.reset();
    i_state.swipe.reset();
    i_state.swipeArmed = false;
    i_state.phase = MirrorStopped{stopped->error};
    out.emplace_back(EndDeviceWork{});
  }
  return {std::move(i_state), std::move(out)};
}

}  // namespace

mvu::Step<MirrorState, MirrorCmd> MirrorUpdate::apply(State i_state,
                                                      const Msg& i_msg) {
  return std::visit(
      mvu::Overloaded{
          [&i_state](const DeviceChosen& i_choice) {
            return deviceChosen(std::move(i_state), i_choice);
          },
          [&i_state](const DisplaysAsked&) {
            std::vector<MirrorCmd> out;
            if (!MirrorUpdate::isActive(i_state)) {
              askForDisplays(i_state, out);
            }
            return Step{std::move(i_state), std::move(out)};
          },
          [&i_state](const DisplayChosen& i_choice) {
            return displayChosen(std::move(i_state), i_choice);
          },
          [&i_state](const StartPressed&) {
            return startPressed(std::move(i_state));
          },
          [&i_state](const StopPressed&) {
            return stopPressed(std::move(i_state));
          },
          [&i_state](const RetryPressed&) {
            return Step{std::move(i_state), {RetryDevices{}}};
          },
          [&i_state](const KeyboardToggled&) {
            i_state.keyboardOn = !i_state.keyboardOn;
            return Step{std::move(i_state), {}};
          },
          [&i_state](const SwipeToggled&) {
            return swipeToggled(std::move(i_state));
          },
          [&i_state](const Pointer& i_pointer) {
            return pointer(std::move(i_state), i_pointer);
          },
          [&i_state](const Wheel& i_wheel) {
            return wheel(std::move(i_state), i_wheel);
          },
          [&i_state](const Key& i_key) {
            if (!sendsKeys(i_state)) {
              return Step{std::move(i_state), {}};
            }
            return Step{
                std::move(i_state),
                {SendControl{InjectKeycode{i_key.action, i_key.androidKeycode,
                                           0U, i_key.meta}}}};
          },
          [&i_state](const TextTyped& i_text) {
            if (!sendsKeys(i_state) || i_text.utf8.empty()) {
              return Step{std::move(i_state), {}};
            }
            return Step{std::move(i_state),
                        {SendControl{InjectText{i_text.utf8}}}};
          },
          [&i_state](const NavPressed& i_nav) {
            return navPressed(std::move(i_state), i_nav);
          },
          [&i_state](const PanelToggled&) {
            i_state.panelOpen = !i_state.panelOpen;
            return Step{std::move(i_state), {}};
          },
          [&i_state](const OverlayToggled&) {
            i_state.overlayShown = !i_state.overlayShown;
            return Step{std::move(i_state), {}};
          },
          [&i_state](const PluginKey& i_key) {
            if (!isRunning(i_state)) {
              return Step{std::move(i_state), {}};
            }
            return Step{
                std::move(i_state),
                {SendControl{InjectKeycode{i_key.action, i_key.code, 0U, 0U}}}};
          },
          [&i_state](const PluginTouch& i_touch) {
            return pluginTouch(std::move(i_state), i_touch);
          },
          [&i_state](const PluginText& i_text) {
            if (!isRunning(i_state) || i_text.utf8.empty()) {
              return Step{std::move(i_state), {}};
            }
            return Step{std::move(i_state),
                        {SendControl{InjectText{i_text.utf8}}}};
          },
          [&i_state](const PluginShell& i_shell) {
            return pluginShell(std::move(i_state), i_shell);
          },
          [&i_state](const PluginExec& i_exec) {
            return pluginExec(std::move(i_state), i_exec);
          },
          [&i_state](const PluginOpenStream& i_open) {
            return pluginOpenStream(std::move(i_state), i_open);
          },
          [&i_state](const PluginPush& i_push) {
            return pluginPush(std::move(i_state), i_push);
          },
          [&i_state](const DevicesChanged& i_changed) {
            return devicesChanged(std::move(i_state), i_changed);
          },
          [&i_state](const FromMirror& i_from) {
            return fromMirror(std::move(i_state), i_from.event);
          },
      },
      i_msg);
}

bool MirrorUpdate::isActive(const State& i_state) {
  return std::holds_alternative<MirrorPushing>(i_state.phase) ||
         std::holds_alternative<MirrorStarting>(i_state.phase) ||
         std::holds_alternative<MirrorRunning>(i_state.phase);
}

bool MirrorUpdate::canStart(const State& i_state) {
  return !isActive(i_state) && i_state.chosen &&
         isReady(i_state, *i_state.chosen) && startBlock(i_state).empty();
}

std::string_view MirrorUpdate::startBlock(const State& i_state) {
  if (!i_state.displayId) {
    return "Choose a display first";
  }
  if (!i_state.displays.empty() &&
      !hasDisplay(i_state.displays, *i_state.displayId)) {
    return "This display is not on the device now";
  }
  return {};
}

bool MirrorUpdate::swipeOn(const State& i_state) {
  return i_state.swipeArmed || i_state.swipe.has_value();
}

bool MirrorUpdate::sendsKeys(const State& i_state) {
  return isRunning(i_state) && i_state.keyboardOn;
}

VideoSize MirrorUpdate::videoSize(const State& i_state) {
  return {i_state.videoWidth, i_state.videoHeight};
}

VideoSize MirrorUpdate::displaySize(const State& i_state) {
  if (i_state.videoWidth == 0U || i_state.videoHeight == 0U) {
    return {};
  }
  for (const Display& display : i_state.displays) {
    if (display.id != i_state.displayId || display.width == 0U ||
        display.height == 0U) {
      continue;
    }
    // The list has the display as it was turned when it was read.
    const bool wideVideo = i_state.videoWidth > i_state.videoHeight;
    const bool wideDisplay = display.width > display.height;
    if (wideVideo == wideDisplay) {
      return {display.width, display.height};
    }
    return {display.height, display.width};
  }
  return {i_state.videoWidth, i_state.videoHeight};
}

}  // namespace iv::scrcpy
