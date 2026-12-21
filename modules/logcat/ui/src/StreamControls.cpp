#include "iv/logcat/ui/StreamControls.h"

#include <imgui.h>

#include <algorithm>
#include <optional>
#include <string_view>
#include <vector>

#include "iv/logcat/app/stream/StreamUpdate.h"
#include "iv/ui/Button.h"
#include "iv/ui/Dropdown.h"
#include "iv/ui/Icons.h"
#include "iv/ui/ToggleButton.h"

namespace iv::logcat {
namespace {

constexpr float DEVICE_WIDTH = 160.0F;
constexpr float DEVICE_LIST_WIDTH = 300.0F;
// Start, Stop and Retry take the same place.
constexpr float ACTION_WIDTH = 72.0F;
// As wide as the action and pause buttons.
constexpr float NEW_WINDOW_WIDTH = 104.0F;

// Why a device cannot be streamed from.
std::string_view noteOf(const ports::DeviceStatus i_status) {
  if (i_status == ports::DEVICE_STATUS_UNAUTHORIZED) {
    return "allow this computer on the device";
  }
  if (i_status == ports::DEVICE_STATUS_OFFLINE) {
    return "offline";
  }
  if (i_status == ports::DEVICE_STATUS_OTHER) {
    return "not ready";
  }
  return {};
}

// What the chooser shows.
std::string_view labelOf(const StreamState& i_state, const bool i_unreachable) {
  if (i_unreachable) {
    return "adb not reachable";
  }
  if (StreamUpdate::isActive(i_state)) {
    return i_state.serial;
  }
  if (i_state.chosen) {
    return *i_state.chosen;
  }
  const bool anyReady = std::ranges::contains(
      i_state.devices, ports::DEVICE_STATUS_READY, &ports::Device::status);
  return anyReady ? "Choose a device" : "No device";
}

void chooser(const StreamState& i_state, const bool i_unreachable,
             const ui::Look& i_look,
             const mvu::Dispatch<StreamMsg>& i_dispatch) {
  std::vector<ui::DropdownOption> options;
  options.reserve(i_state.devices.size());
  std::optional<size_t> chosen;
  for (const ports::Device& device : i_state.devices) {
    if (device.serial == i_state.chosen) {
      chosen = options.size();
    }
    options.push_back(
        {.label = device.serial,
         .note = noteOf(device.status),
         .disabled = device.status != ports::DEVICE_STATUS_READY});
  }
  const auto picked = ui::Dropdown::draw(
      {.id = "device",
       .icon = i_unreachable ? ui::ICON_CIRCLE_ALERT : ui::ICON_SMARTPHONE,
       .label = labelOf(i_state, i_unreachable),
       .options = options,
       .chosen = chosen,
       .empty = "No devices connected",
       .width = DEVICE_WIDTH,
       .listWidth = DEVICE_LIST_WIDTH,
       .monospace = true,
       .wrong = i_unreachable,
       .disabled = i_unreachable || StreamUpdate::isActive(i_state)},
      i_look);
  if (picked) {
    i_dispatch.send(DeviceChosen{i_state.devices[*picked].serial});
  }
}

}  // namespace

void StreamControls::actionButton(const StreamState& i_state,
                                  const ui::Look& i_look,
                                  const mvu::Dispatch<StreamMsg>& i_dispatch) {
  const bool active = StreamUpdate::isActive(i_state);
  const bool unreachable = !active && i_state.devicesError.has_value();
  if (active) {
    if (ui::Button::draw({.id = "stream",
                          .icon = ui::ICON_SQUARE,
                          .label = "Stop",
                          .width = ACTION_WIDTH},
                         i_look)) {
      i_dispatch.send(StreamStopPressed{});
    }
  } else if (unreachable) {
    if (ui::Button::draw({.id = "stream",
                          .icon = ui::ICON_ROTATE_CW,
                          .label = "Retry",
                          .width = ACTION_WIDTH},
                         i_look)) {
      i_dispatch.send(DevicesRetryPressed{});
    }
  } else if (ui::Button::draw({.id = "stream",
                               .icon = ui::ICON_PLAY,
                               .label = "Start",
                               .disabled = !StreamUpdate::canStart(i_state),
                               .width = ACTION_WIDTH},
                              i_look)) {
    i_dispatch.send(StreamStartPressed{});
  }
}

bool StreamControls::draw(const StreamControlsInput& i_input,
                          const ui::Look& i_look,
                          const mvu::Dispatch<StreamMsg>& i_dispatch) {
  const StreamState& state = i_input.stream;
  const bool active = StreamUpdate::isActive(state);
  const bool unreachable = !active && state.devicesError.has_value();
  const bool chooses = i_input.controls == DEVICE_CONTROLS_FULL;
  // The chooser on the first row, and under it what is done with it.
  const ImVec2 start = ImGui::GetCursorScreenPos();
  if (chooses) {
    chooser(state, unreachable, i_look, i_dispatch);
    ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + ui::TOOLBAR_ROW_STEP));
  }
  actionButton(state, i_look, i_dispatch);

  ImGui::SameLine(0.0F, ui::SPACING_8);
  const bool paused = active && !i_input.following;
  if (ui::ToggleButton::draw(
          {.id = "pause",
           .label = paused ? ui::ICON_PLAY : ui::ICON_PAUSE,
           .on = paused,
           .tooltip = paused ? "Resume: follow the newest line"
                             : "Pause the view. Capture goes on",
           .disabled = !active},
          i_look)) {
    if (paused) {
      i_dispatch.send(StreamResumePressed{});
    } else {
      i_dispatch.send(StreamPausePressed{});
    }
  }
  if (chooses || !i_input.newWindow) {
    return false;
  }
  ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + ui::TOOLBAR_ROW_STEP));
  return ui::Button::draw(
      {.id = "new-window",
       .icon = ui::ICON_APP_WINDOW,
       .label = "New window",
       .disabled = !i_input.canFork,
       .tooltip = i_input.canFork
                      ? "Open this log in a new window, which goes on "
                        "streaming by itself"
                      : "Only a stream can open in a new window",
       .width = NEW_WINDOW_WIDTH},
      i_look);
}

}  // namespace iv::logcat
