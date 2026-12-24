#include "iv/devicebar/ui/DeviceBarView.h"

#include <imgui.h>

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "iv/ui/Button.h"
#include "iv/ui/Dropdown.h"
#include "iv/ui/Icons.h"
#include "iv/ui/Text.h"
#include "iv/ui/Theme.h"
#include "iv/ui/ThemeDropdown.h"
#include "iv/ui/Toolbar.h"

namespace iv::devicebar {
namespace {

constexpr float DEVICE_WIDTH = 240.0F;
constexpr float DEVICE_LIST_WIDTH = 360.0F;
constexpr float ACTION_WIDTH = 72.0F;

std::string_view noteOf(const ports::DeviceStatus i_status) {
  if (i_status == ports::DEVICE_STATUS_UNAUTHORIZED) {
    return "not allowed on this computer";
  }
  if (i_status == ports::DEVICE_STATUS_OFFLINE) {
    return "offline";
  }
  if (i_status == ports::DEVICE_STATUS_OTHER) {
    return "not ready";
  }
  return {};
}

// The theme drop-down, at the right end of the bar. With no theme picked, the
// shown theme follows the system.
void themeControl(const DeviceBarState& i_state, const ui::Look& i_look,
                  const mvu::Dispatch<DeviceBarMsg>& i_dispatch) {
  const ImVec2 next = ImGui::GetCursorScreenPos();
  const float right = ImGui::GetWindowPos().x + ImGui::GetWindowSize().x;
  const float x =
      std::max(next.x, right - ui::ThemeDropdown::WIDTH - ui::SPACING_8);
  ImGui::SetCursorScreenPos(ImVec2(x, next.y));
  const bool follows =
      !i_state.theme || !ui::Theme::find(*i_state.theme).has_value();
  if (const auto picked = ui::ThemeDropdown::draw(
          {.shown = i_look.theme, .followsSystem = follows}, i_look)) {
    std::optional<std::string> name;
    if (picked->theme) {
      name = std::string(ui::Theme::palette(*picked->theme).name);
    }
    i_dispatch.send(ThemePicked{std::move(name)});
  }
}

// The word Device, the drop-down, and when adb cannot be reached, Retry and
// the reason.
void deviceControls(const DeviceBarState& i_state, const ui::Look& i_look,
                    const mvu::Dispatch<DeviceBarMsg>& i_dispatch) {
  const bool unreachable = i_state.devicesError.has_value();
  ui::Text::draw({.text = "Device", .kind = ui::TEXT_KIND_DIM}, i_look);
  ImGui::SameLine(0.0F, ui::SPACING_8);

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
  std::string_view label = "No device";
  if (unreachable) {
    label = "adb is not reachable";
  } else if (i_state.chosen) {
    label = *i_state.chosen;
  } else if (!options.empty()) {
    label = "Choose a device";
  }
  const auto picked = ui::Dropdown::draw(
      {.id = "device",
       .icon = unreachable ? ui::ICON_CIRCLE_ALERT : ui::ICON_SMARTPHONE,
       .label = label,
       .options = options,
       .chosen = chosen,
       .empty = "No devices connected",
       .width = DEVICE_WIDTH,
       .listWidth = DEVICE_LIST_WIDTH,
       .monospace = true,
       .wrong = unreachable,
       .disabled = unreachable},
      i_look);
  if (picked) {
    i_dispatch.send(DevicePicked{i_state.devices[*picked].serial});
  }

  if (unreachable) {
    ImGui::SameLine(0.0F, ui::SPACING_8);
    if (ui::Button::draw({.id = "retry",
                          .icon = ui::ICON_ROTATE_CW,
                          .label = "Retry",
                          .width = ACTION_WIDTH},
                         i_look)) {
      i_dispatch.send(DevicesRetryPressed{});
    }
    ImGui::SameLine(0.0F, ui::SPACING_12);
    ui::Text::draw(
        {.text = i_state.devicesError->message, .kind = ui::TEXT_KIND_DIM},
        i_look);
  }
}

}  // namespace

ui::ThemeId DeviceBarView::themeOf(const std::optional<std::string>& i_name,
                                   const bool i_systemPrefersDark) {
  if (i_name) {
    if (const auto theme = ui::Theme::find(*i_name)) {
      return *theme;
    }
  }
  return ui::Theme::forSystem(i_systemPrefersDark);
}

void DeviceBarView::draw(const DeviceBarInput& i_input, const ui::Look& i_look,
                         const mvu::Dispatch<DeviceBarMsg>& i_dispatch) {
  ui::Toolbar::begin("device-bar", i_look);
  if (i_input.devices) {
    deviceControls(i_input.state, i_look, i_dispatch);
    ImGui::SameLine(0.0F, ui::SPACING_12);
  }
  themeControl(i_input.state, i_look, i_dispatch);
  ui::Toolbar::end();
}

}  // namespace iv::devicebar
