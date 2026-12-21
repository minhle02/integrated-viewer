#include "iv/terminal/ui/TerminalView.h"

#include <imgui.h>

#include <algorithm>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "TerminalParts.h"
#include "iv/terminal/app/TerminalUpdate.h"
#include "iv/ui/Dropdown.h"
#include "iv/ui/Icons.h"
#include "iv/ui/StatusBar.h"
#include "iv/ui/Toolbar.h"

namespace iv::terminal {
namespace {

constexpr float DEVICE_WIDTH = 180.0F;
constexpr float DEVICE_LIST_WIDTH = 320.0F;
constexpr std::string_view TERM_NAME = "xterm-256color";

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

void deviceChooser(const TerminalState& i_state, const bool i_unreachable,
                   const ui::Look& i_look,
                   const mvu::Dispatch<TerminalMsg>& i_dispatch) {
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
  if (i_unreachable) {
    label = "adb not reachable";
  } else if (i_state.chosen) {
    label = *i_state.chosen;
  } else if (!options.empty()) {
    label = "Choose a device";
  }
  const auto picked = ui::Dropdown::draw(
      {.id = "device",
       .icon = i_unreachable ? ui::ICON_CIRCLE_ALERT : ui::ICON_SMARTPHONE,
       .label = label,
       .options = options,
       .chosen = chosen,
       .empty = "No devices connected",
       .width = DEVICE_WIDTH,
       .listWidth = DEVICE_LIST_WIDTH,
       .monospace = true,
       .wrong = i_unreachable,
       .disabled = i_unreachable || TerminalUpdate::isActive(i_state)},
      i_look);
  if (picked) {
    i_dispatch.send(DeviceChosen{i_state.devices[*picked].serial});
  }
}

void toolbar(const TerminalState& i_state, const ui::Look& i_look,
             const mvu::Dispatch<TerminalMsg>& i_dispatch) {
  const bool active = TerminalUpdate::isActive(i_state);
  const bool unreachable = !active && i_state.devicesError.has_value();
  ui::Toolbar::begin("terminal-bar", i_look);
  deviceChooser(i_state, unreachable, i_look, i_dispatch);
  ImGui::SameLine(0.0F, ui::SPACING_8);
  TerminalParts::actionButton(i_state, i_look, i_dispatch);
  ui::Toolbar::divider(i_look);
  TerminalParts::rootButtons(i_state, i_look, i_dispatch);
  ui::Toolbar::end();
}

void statusLine(const TerminalState& i_state, const ui::Look& i_look) {
  ui::StatusBar::begin("terminal-status", i_look);
  const std::string serial = i_state.chosen.value_or(std::string());
  if (i_state.restarting) {
    ui::StatusBar::dot(ui::MARK_COLOR_YELLOW, i_look);
    ui::StatusBar::text(i_state.restarting->user == ports::ADBD_USER_ROOT
                            ? "Restarting adbd as root"
                            : "Restarting adbd as shell",
                        i_look);
  } else if (std::holds_alternative<ShellRunning>(i_state.phase)) {
    ui::StatusBar::dot(ui::MARK_COLOR_GREEN, i_look);
    ui::StatusBar::text(std::format("Shell on {}", serial), i_look);
    if (i_state.isRoot) {
      ImGui::SameLine(0.0F, ui::SPACING_16);
      ui::StatusBar::text(*i_state.isRoot ? "user root" : "user shell", i_look);
    }
    ImGui::SameLine(0.0F, ui::SPACING_16);
    ui::StatusBar::text(std::format("{}×{}", i_state.cols, i_state.rows),
                        i_look);
    ImGui::SameLine(0.0F, ui::SPACING_16);
    ui::StatusBar::text(TERM_NAME, i_look);
  } else if (std::holds_alternative<ShellStarting>(i_state.phase)) {
    ui::StatusBar::dot(ui::MARK_COLOR_YELLOW, i_look);
    ui::StatusBar::text(std::format("Opening the shell on {}", serial), i_look);
  } else if (const auto* const ended =
                 std::get_if<ShellEnded>(&i_state.phase)) {
    if (ended->error) {
      ui::StatusBar::dot(ui::MARK_COLOR_RED, i_look);
      ui::StatusBar::text(ended->error->message, i_look, true);
    } else {
      ui::StatusBar::dot(ui::MARK_COLOR_ORANGE, i_look);
      ui::StatusBar::text(
          ended->exitCode ? std::format("The shell ended (exit code {})",
                                        static_cast<uint32_t>(*ended->exitCode))
                          : std::string("The shell ended"),
          i_look);
    }
  } else {
    ui::StatusBar::text("No shell", i_look);
  }
  ui::StatusBar::end();
}

}  // namespace

TerminalView::TerminalView(ScreenView& o_screen) : m_screen(o_screen) {}

void TerminalView::draw(const TerminalState& i_state, const ui::Look& i_look,
                        const mvu::Dispatch<TerminalMsg>& i_dispatch) {
  const ImGuiViewport& viewport = *ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(viewport.WorkPos);
  ImGui::SetNextWindowSize(viewport.WorkSize);
  const auto flags = static_cast<ImGuiWindowFlags>(
      static_cast<uint32_t>(ImGuiWindowFlags_NoDecoration) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoMove) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoSavedSettings) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoBringToFrontOnFocus));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0F);
  ImGui::Begin("terminal", nullptr, flags);
  ImGui::PopStyleVar(2);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0F, 0.0F));

  toolbar(i_state, i_look, i_dispatch);

  const float quick = TerminalParts::quickHeight(
      i_state, ImGui::GetContentRegionAvail().x, i_look);
  const float body = std::max(
      1.0F, ImGui::GetContentRegionAvail().y - ui::STATUS_BAR_HEIGHT - quick);
  TerminalParts::screenArea(i_state, m_screen,
                            "Choose a device, then press Start.", body, i_look,
                            i_dispatch);

  TerminalParts::quickBar(i_state, m_dialog, i_look, i_dispatch);
  statusLine(i_state, i_look);
  ImGui::PopStyleVar();
  ImGui::End();
  m_dialog.draw(i_state, i_look, i_dispatch);
}

}  // namespace iv::terminal
