#include "iv/scrcpy/ui/MirrorView.h"

#include <imgui.h>

#include <algorithm>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "MirrorParts.h"
#include "iv/scrcpy/app/MirrorUpdate.h"
#include "iv/ui/Dropdown.h"
#include "iv/ui/Icons.h"
#include "iv/ui/StatusBar.h"
#include "iv/ui/Theme.h"
#include "iv/ui/Toolbar.h"

namespace iv::scrcpy {
namespace {

constexpr float DEVICE_WIDTH = 180.0F;
constexpr float DEVICE_LIST_WIDTH = 320.0F;
constexpr std::string_view CODEC = "H.264";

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

void deviceChooser(const MirrorState& i_state, const bool i_unreachable,
                   const ui::Look& i_look,
                   const mvu::Dispatch<MirrorMsg>& i_dispatch) {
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
       .disabled = i_unreachable || MirrorUpdate::isActive(i_state)},
      i_look);
  if (picked) {
    i_dispatch.send(DeviceChosen{i_state.devices[*picked].serial});
  }
}

void toolbar(const MirrorState& i_state, const Overlay* const i_overlay,
             const ui::Look& i_look,
             const mvu::Dispatch<MirrorMsg>& i_dispatch) {
  const bool active = MirrorUpdate::isActive(i_state);
  const bool unreachable = !active && i_state.devicesError.has_value();
  ui::Toolbar::begin("mirror-bar", i_look);
  deviceChooser(i_state, unreachable, i_look, i_dispatch);
  ImGui::SameLine(0.0F, ui::SPACING_8);
  MirrorParts::displayChooser(i_state, i_look, i_dispatch);
  ImGui::SameLine(0.0F, ui::SPACING_8);
  MirrorParts::actionButton(i_state, i_look, i_dispatch);
  MirrorParts::swipeButton(i_state, i_look, i_dispatch);
  MirrorParts::rightButtons(i_state, i_overlay, i_look, i_dispatch);
  ui::Toolbar::end();
}

// i_note: what the overlay says, such as who has the mouse. It takes the place
// of the note on the keys.
void statusLine(const MirrorState& i_state,
                const std::optional<std::string>& i_note,
                const ui::Look& i_look) {
  ui::StatusBar::begin("mirror-status", i_look);
  if (const auto* const running = std::get_if<MirrorRunning>(&i_state.phase)) {
    ui::StatusBar::dot(ui::MARK_COLOR_GREEN, i_look);
    ui::StatusBar::text(std::format("Mirroring {}", running->deviceName),
                        i_look);
    ImGui::SameLine(0.0F, ui::SPACING_16);
    ui::StatusBar::text(
        std::format("{} x {}", i_state.videoWidth, i_state.videoHeight),
        i_look);
    ImGui::SameLine(0.0F, ui::SPACING_16);
    ui::StatusBar::text(CODEC, i_look);
    if (i_note) {
      ImGui::SameLine(0.0F, ui::SPACING_16);
      MirrorParts::overlayNote(*i_note, i_look);
    } else if (i_state.keyboardOn) {
      ImGui::SameLine(0.0F, ui::SPACING_16);
      ui::StatusBar::text("Keys go to the device", i_look);
    }
  } else if (MirrorUpdate::isActive(i_state)) {
    ui::StatusBar::dot(ui::MARK_COLOR_YELLOW, i_look);
    ui::StatusBar::text("Starting the mirror", i_look);
  } else if (const auto* const stopped =
                 std::get_if<MirrorStopped>(&i_state.phase)) {
    ui::StatusBar::text(stopped->error ? "The mirror stopped" : "Stopped",
                        i_look, stopped->error.has_value());
  } else {
    ui::StatusBar::text("Not mirroring", i_look);
  }
  ui::StatusBar::end();
}

}  // namespace

MirrorView::MirrorView(Screen& o_screen, Overlay* const o_overlay)
    : m_screen(o_screen), m_overlay(o_overlay) {}

void MirrorView::draw(const MirrorState& i_state, const ui::Look& i_look,
                      const mvu::Dispatch<MirrorMsg>& i_dispatch) {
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
  ImGui::Begin("scrcpy", nullptr, flags);
  ImGui::PopStyleVar(2);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0F, 0.0F));

  toolbar(i_state, m_overlay, i_look, i_dispatch);

  const float body =
      std::max(1.0F, ImGui::GetContentRegionAvail().y - ui::STATUS_BAR_HEIGHT);
  const Rect area = MirrorParts::area(i_state, m_screen, m_overlay,
                                      "Choose a device, then press Start.",
                                      body, i_look, i_dispatch);

  statusLine(i_state,
             m_overlay != nullptr ? m_overlay->statusNote() : std::nullopt,
             i_look);
  ImGui::PopStyleVar();
  ImGui::End();
  // After the picture and its window, so that it floats over them.
  if (m_overlay != nullptr) {
    m_overlay->draw(area, MirrorParts::overlayFrame(i_state), i_look);
  }
}

}  // namespace iv::scrcpy
