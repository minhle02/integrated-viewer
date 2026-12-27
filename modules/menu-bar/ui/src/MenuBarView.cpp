#include "iv/menubar/ui/MenuBarView.h"

#include <imgui.h>

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "iv/ui/Button.h"
#include "iv/ui/Chip.h"
#include "iv/ui/Dropdown.h"
#include "iv/ui/Icons.h"
#include "iv/ui/MarkColor.h"
#include "iv/ui/MenuButton.h"
#include "iv/ui/SelectableText.h"
#include "iv/ui/Text.h"
#include "iv/ui/Theme.h"
#include "iv/ui/ThemeDropdown.h"
#include "iv/ui/Toolbar.h"
#include "iv/ui/Tooltip.h"

namespace iv::menubar {
namespace {

constexpr float DEVICE_WIDTH = 250.0F;
constexpr float DEVICE_LIST_WIDTH = 360.0F;
constexpr float ACTION_WIDTH = 72.0F;
// The title is no wider than this.
constexpr float TITLE_WIDEST = 360.0F;
// Between the title and the groups at the right end, at the least.
constexpr float TITLE_GAP = ui::SPACING_16;
// Between two controls of a group, and before the reason.
constexpr float GAP = ui::SPACING_8;
constexpr float REASON_GAP = ui::SPACING_12;
// The divider between two groups, with its room at each side.
constexpr float DIVIDER = ui::SPACING_12 + 1.0F + ui::SPACING_12;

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

ui::TextSpec reasonSpec(const MenuBarState& i_state, const float i_width) {
  return {.text = i_state.devicesError
                      ? std::string_view(i_state.devicesError->message)
                      : std::string_view{},
          .kind = ui::TEXT_KIND_DIM,
          .width = i_width};
}

ui::MenuButtonSpec viewSpec(const ViewPanel& i_panel) {
  const bool off = !i_panel.draw;
  return {.id = "view",
          .label = "View",
          .disabled = off,
          .tooltip = off ? i_panel.offReason : std::string_view{}};
}

ui::SelectableTextSpec titleSpec(const std::string_view i_title,
                                 const float i_width) {
  return {.id = "title",
          .text = i_title,
          .width = i_width,
          .oneLine = true,
          .strong = true,
          .mark = ui::MARK_COLOR_BLUE};
}

ui::ChipSpec chipSpec(const RemoteChip i_remote) {
  switch (i_remote) {
    case REMOTE_CHIP_ON:
      return {.text = "Remote ADB: On", .tone = ui::CHIP_TONE_ON};
    case REMOTE_CHIP_FAILED:
      return {.text = "Remote ADB: Fail", .tone = ui::CHIP_TONE_WRONG};
    case REMOTE_CHIP_NONE:
    case REMOTE_CHIP_LOADING:
    case REMOTE_CHIP_MAX:
      break;
  }
  return {.text = "Remote ADB: Loading..."};
}

// Where each part of the bar goes: the width of the title, and of the reason
// when adb cannot be reached, then of all that is at the right end.
struct Widths {
  float title = 0.0F;
  float reason = 0.0F;
  float right = 0.0F;
};

// The groups at the right end are of fixed widths. The title gets the room
// that is left, up to its own width; the reason gets the room after that.
Widths widthsOf(const MenuBarInput& i_input, const ui::Look& i_look,
                const float i_room) {
  const bool unreachable =
      i_input.devices && i_input.state.devicesError.has_value();
  float fixed = ui::ThemeDropdown::WIDTH;
  if (i_input.view != nullptr) {
    fixed += ui::MenuButton::width(viewSpec(*i_input.view), i_look) + GAP;
  }
  if (i_input.devices) {
    fixed += DEVICE_WIDTH + DIVIDER;
    if (unreachable) {
      fixed += GAP + ACTION_WIDTH + REASON_GAP;
    }
  }
  // The chip stands at the left, and takes its room from the title.
  const float chip =
      i_input.remote == REMOTE_CHIP_NONE
          ? 0.0F
          : ui::Chip::width(chipSpec(i_input.remote), i_look) + GAP;
  fixed += chip;
  Widths widths;
  if (!i_input.title.empty()) {
    widths.title = std::min(
        {TITLE_WIDEST,
         ui::SelectableText::width(titleSpec(i_input.title, 0.0F), i_look),
         std::max(0.0F, i_room - fixed - TITLE_GAP)});
  }
  if (unreachable) {
    const float used = widths.title > 0.0F ? widths.title + TITLE_GAP : 0.0F;
    widths.reason = std::min(
        ui::Text::width(reasonSpec(i_input.state, 0.0F), i_look) + 1.0F,
        std::max(0.0F, i_room - fixed - used));
  }
  widths.right = fixed - chip + widths.reason;
  return widths;
}

// The theme drop-down. With no theme picked, the shown theme follows the
// system.
void themeControl(const MenuBarState& i_state, const ui::Look& i_look,
                  const mvu::Dispatch<MenuBarMsg>& i_dispatch) {
  const bool follows =
      !i_state.theme || !ui::Theme::find(*i_state.theme).has_value();
  if (const auto picked = ui::ThemeDropdown::draw(
          {.shown = i_look.theme, .followsSystem = follows, .prefix = "Theme:"},
          i_look)) {
    std::optional<std::string> name;
    if (picked->theme) {
      name = std::string(ui::Theme::palette(*picked->theme).name);
    }
    i_dispatch.send(ThemePicked{std::move(name)});
  }
}

// The drop-down of the devices, and when adb cannot be reached, Retry and the
// reason, in i_reason.
void deviceGroup(const MenuBarState& i_state, const float i_reason,
                 const ui::Look& i_look,
                 const mvu::Dispatch<MenuBarMsg>& i_dispatch) {
  const bool unreachable = i_state.devicesError.has_value();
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
  const auto picked = ui::Dropdown::draw({.id = "device",
                                          .prefix = "Device:",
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
    ImGui::SameLine(0.0F, GAP);
    if (ui::Button::draw({.id = "retry",
                          .icon = ui::ICON_ROTATE_CW,
                          .label = "Retry",
                          .width = ACTION_WIDTH},
                         i_look)) {
      i_dispatch.send(DevicesRetryPressed{});
    }
    ImGui::SameLine(0.0F, REASON_GAP);
    const ui::TextSpec reason = reasonSpec(i_state, i_reason);
    if (i_reason > 0.0F) {
      ui::Text::draw(reason, i_look);
      // Cut: the tooltip shows all of it.
      if (ui::Text::width(reason, i_look) + 1.0F > i_reason) {
        ui::Tooltip::show(reason.text);
      }
    } else {
      ImGui::Dummy(ImVec2(0.0F, ui::CONTROL_HEIGHT));
    }
  }
}

}  // namespace

ui::ThemeId MenuBarView::themeOf(const std::optional<std::string>& i_name,
                                 const bool i_systemPrefersDark) {
  if (i_name) {
    if (const auto theme = ui::Theme::find(*i_name)) {
      return *theme;
    }
  }
  return ui::Theme::forSystem(i_systemPrefersDark);
}

void MenuBarView::draw(const MenuBarInput& i_input, const ui::Look& i_look,
                       const mvu::Dispatch<MenuBarMsg>& i_dispatch) {
  ui::Toolbar::begin("menu-bar", i_look);
  const ImVec2 start = ImGui::GetCursorScreenPos();
  const float right =
      ImGui::GetWindowPos().x + ImGui::GetWindowSize().x - ui::SPACING_8;
  const Widths widths = widthsOf(i_input, i_look, right - start.x);
  if (widths.title > 0.0F) {
    ui::SelectableText::draw(titleSpec(i_input.title, widths.title), i_look);
  }
  float left = start.x + widths.title;
  if (i_input.remote != REMOTE_CHIP_NONE) {
    const ui::ChipSpec chip = chipSpec(i_input.remote);
    const float at = widths.title > 0.0F ? left + GAP : start.x;
    ImGui::SetCursorScreenPos(ImVec2(at, start.y));
    ui::Chip::draw(chip, i_look);
    left = at + ui::Chip::width(chip, i_look) + GAP;
  }
  ImGui::SetCursorScreenPos(
      ImVec2(std::max(left, right - widths.right), start.y));
  if (i_input.devices) {
    deviceGroup(i_input.state, widths.reason, i_look, i_dispatch);
    ui::Toolbar::divider(i_look);
  }
  if (i_input.view != nullptr) {
    const ViewPanel& panel = *i_input.view;
    ui::MenuButton::draw(viewSpec(panel), i_look,
                         [&panel, &i_look] { return panel.draw(i_look); });
    ImGui::SameLine(0.0F, GAP);
  }
  themeControl(i_input.state, i_look, i_dispatch);
  ui::Toolbar::end();
}

}  // namespace iv::menubar
