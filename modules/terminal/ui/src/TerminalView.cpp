#include "iv/terminal/ui/TerminalView.h"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "TerminalIcons.h"
#include "iv/terminal/app/TerminalUpdate.h"
#include "iv/ui/Button.h"
#include "iv/ui/Dropdown.h"
#include "iv/ui/EmptyState.h"
#include "iv/ui/Icons.h"
#include "iv/ui/StatusBar.h"
#include "iv/ui/Text.h"
#include "iv/ui/Theme.h"
#include "iv/ui/Toolbar.h"

namespace iv::terminal {
namespace {

constexpr float DEVICE_WIDTH = 180.0F;
constexpr float DEVICE_LIST_WIDTH = 320.0F;
constexpr float ACTION_WIDTH = 72.0F;
constexpr float ROOT_WIDTH = 80.0F;
constexpr float QUICK_PADDING = 6.0F;
constexpr float TAB_PADDING = 12.0F;
constexpr float TAB_LINE = 2.0F;
constexpr float SWATCH_SIZE = 8.0F;
constexpr float CHIP_PADDING = 24.0F;  // both sides of a button's words
constexpr float CLOSE_WIDTH = 30.0F;
constexpr float ROW_GAP = 4.0F;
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

uint32_t packed(const ui::Look& i_look, const ui::ColorToken i_token) {
  return ui::Theme::packed(ui::Theme::color(i_look.mode, i_token));
}

uint32_t markPacked(const ui::Look& i_look, const ui::MarkColor i_mark) {
  return ui::Theme::packed(ui::Theme::mark(i_look.mode, i_mark));
}

std::string upper(std::string i_text) {
  for (char& letter : i_text) {
    letter =
        static_cast<char>(std::toupper(static_cast<unsigned char>(letter)));
  }
  return i_text;
}

float textWidth(const std::string_view i_text, const ui::Look& i_look) {
  return ui::Text::width({.text = i_text}, i_look);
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
  if (active) {
    if (ui::Button::draw({.id = "action",
                          .icon = ui::ICON_SQUARE,
                          .label = "Stop",
                          .width = ACTION_WIDTH},
                         i_look)) {
      i_dispatch.send(StopPressed{});
    }
  } else if (unreachable) {
    if (ui::Button::draw({.id = "action",
                          .icon = ui::ICON_ROTATE_CW,
                          .label = "Retry",
                          .width = ACTION_WIDTH},
                         i_look)) {
      i_dispatch.send(RetryPressed{});
    }
  } else if (ui::Button::draw({.id = "action",
                               .icon = ui::ICON_PLAY,
                               .label = "Start",
                               .disabled = !TerminalUpdate::canStart(i_state),
                               .width = ACTION_WIDTH},
                              i_look)) {
    i_dispatch.send(StartPressed{});
  }
  ui::Toolbar::divider(i_look);
  const bool canRestart = TerminalUpdate::canRestartAdbd(i_state);
  if (ui::Button::draw({.id = "root",
                        .icon = ICON_SHIELD,
                        .label = "Root",
                        .disabled = !canRestart,
                        .tooltip = "Restart adbd as root",
                        .width = ROOT_WIDTH},
                       i_look)) {
    i_dispatch.send(RootPressed{});
  }
  ImGui::SameLine(0.0F, ui::SPACING_4);
  if (ui::Button::draw({.id = "unroot",
                        .icon = ICON_SHIELD_OFF,
                        .label = "Unroot",
                        .disabled = !canRestart,
                        .tooltip = "Restart adbd as shell",
                        .width = ROOT_WIDTH},
                       i_look)) {
    i_dispatch.send(UnrootPressed{});
  }
  ui::Toolbar::end();
}

// Where the buttons of an open group go: the line of each, and its left.
struct Placement {
  std::vector<float> lefts;
  std::vector<size_t> lines;
  size_t lineCount = 1U;
  float nameWidth = 0.0F;
};

Placement place(const QuickGroup& i_group, const float i_width,
                const ui::Look& i_look) {
  Placement placement;
  placement.nameWidth = ui::Text::width(
      {.text = upper(i_group.name), .kind = ui::TEXT_KIND_HEADER}, i_look);
  const float start = QUICK_PADDING + placement.nameWidth + ui::SPACING_12;
  const float limit = i_width - CLOSE_WIDTH - QUICK_PADDING;
  float left = start;
  size_t line = 0U;
  for (const QuickCommand& command : i_group.commands) {
    const float width = textWidth(command.label, i_look) + CHIP_PADDING;
    if (left + width > limit && left > start) {
      left = start;
      ++line;
    }
    placement.lefts.push_back(left);
    placement.lines.push_back(line);
    left += width + ui::SPACING_4;
  }
  placement.lineCount = line + 1U;
  return placement;
}

std::vector<const QuickGroup*> openGroups(const TerminalState& i_state) {
  std::vector<const QuickGroup*> groups;
  for (const uint32_t id : i_state.openGroups) {
    if (const QuickGroup* group =
            QuickCommands::findGroup(i_state.groups, id)) {
      groups.push_back(group);
    }
  }
  return groups;
}

bool isOpen(const TerminalState& i_state, const uint32_t i_id) {
  return std::ranges::find(i_state.openGroups, i_id) !=
         i_state.openGroups.end();
}

float quickHeight(const TerminalState& i_state, const float i_width,
                  const ui::Look& i_look) {
  float height = 2.0F * QUICK_PADDING + ui::CONTROL_HEIGHT + 1.0F;
  for (const QuickGroup* group : openGroups(i_state)) {
    const Placement placement = place(*group, i_width, i_look);
    height += static_cast<float>(placement.lineCount) *
              (ui::CONTROL_HEIGHT + ROW_GAP);
  }
  return height;
}

// One tab of a group: a swatch and the name. The open one is raised, with a
// line of its color above it.
bool tab(const QuickGroup& i_group, const bool i_open, const ui::Look& i_look) {
  const float width = SWATCH_SIZE + ui::SPACING_8 +
                      textWidth(i_group.name, i_look) + 2.0F * TAB_PADDING;
  const ImVec2 at = ImGui::GetCursorScreenPos();
  ImGui::PushID(static_cast<int>(i_group.id));
  const bool clicked =
      ImGui::InvisibleButton("tab", ImVec2(width, ui::CONTROL_HEIGHT));
  const bool hovered = ImGui::IsItemHovered();
  ImGui::PopID();
  ImDrawList& list = *ImGui::GetWindowDrawList();
  const ImVec2 end(at.x + width, at.y + ui::CONTROL_HEIGHT);
  if (i_open) {
    list.AddRectFilled(at, end, packed(i_look, ui::COLOR_TOKEN_RAISED));
    list.AddRectFilled(at, ImVec2(end.x, at.y + TAB_LINE),
                       markPacked(i_look, i_group.color));
  } else if (hovered) {
    list.AddRectFilled(at, end, packed(i_look, ui::COLOR_TOKEN_HOVER));
  }
  const float middle = at.y + ui::CONTROL_HEIGHT / 2.0F;
  list.AddRectFilled(
      ImVec2(at.x + TAB_PADDING, middle - SWATCH_SIZE / 2.0F),
      ImVec2(at.x + TAB_PADDING + SWATCH_SIZE, middle + SWATCH_SIZE / 2.0F),
      markPacked(i_look, i_group.color), ui::CORNER_RADIUS);
  const ui::FontRef& font = i_look.fonts.text;
  list.AddText(
      font.font, font.size,
      ImVec2(at.x + TAB_PADDING + SWATCH_SIZE + ui::SPACING_8,
             middle - font.size / 2.0F - 1.0F),
      packed(i_look, i_open ? ui::COLOR_TOKEN_TEXT : ui::COLOR_TOKEN_DIM),
      i_group.name.c_str(), i_group.name.c_str() + i_group.name.size());
  return clicked;
}

void quickBar(const TerminalState& i_state, QuickDialog& o_dialog,
              const ui::Look& i_look,
              const mvu::Dispatch<TerminalMsg>& i_dispatch) {
  const float width = ImGui::GetContentRegionAvail().x;
  const float height = quickHeight(i_state, width, i_look);
  ImGui::PushStyleColor(ImGuiCol_ChildBg, packed(i_look, ui::COLOR_TOKEN_BAR));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
  ImGui::BeginChild("quick-bar", ImVec2(0.0F, height));
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  ImGui::GetWindowDrawList()->AddLine(origin,
                                      ImVec2(origin.x + width, origin.y),
                                      packed(i_look, ui::COLOR_TOKEN_LINE));

  ImGui::SetCursorPos(ImVec2(QUICK_PADDING, QUICK_PADDING));
  if (ui::Button::draw({.id = "edit",
                        .icon = ui::ICON_PENCIL,
                        .tooltip = "Edit quick commands"},
                       i_look)) {
    o_dialog.open();
  }
  if (i_state.groups.empty()) {
    ImGui::SameLine(0.0F, ui::SPACING_8);
    ui::Text::draw({.text = "No quick commands yet. Press the pencil to add a "
                            "group.",
                    .kind = ui::TEXT_KIND_DIM},
                   i_look);
  }
  for (const QuickGroup& group : i_state.groups) {
    ImGui::SameLine(0.0F, ui::SPACING_4);
    if (tab(group, isOpen(i_state, group.id), i_look)) {
      i_dispatch.send(TabToggled{group.id});
    }
  }

  float top = QUICK_PADDING + ui::CONTROL_HEIGHT + 1.0F;
  for (const QuickGroup* group : openGroups(i_state)) {
    const Placement placement = place(*group, width, i_look);
    const std::string name = upper(group->name);
    ImGui::PushID(static_cast<int>(group->id));
    ImGui::SetCursorPos(ImVec2(QUICK_PADDING, top + 4.0F));
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const ui::FontRef& font = i_look.fonts.header;
    ImGui::GetWindowDrawList()->AddText(
        font.font, font.size, at, markPacked(i_look, group->color),
        name.c_str(), name.c_str() + name.size());
    for (size_t index = 0U; index < group->commands.size(); ++index) {
      const QuickCommand& command = group->commands[index];
      ImGui::SetCursorPos(
          ImVec2(placement.lefts[index],
                 top + static_cast<float>(placement.lines[index]) *
                           (ui::CONTROL_HEIGHT + ROW_GAP)));
      ImGui::PushID(static_cast<int>(command.id));
      if (ui::Button::draw(
              {.id = "run",
               .label = command.label,
               .tooltip = command.command,
               .width = textWidth(command.label, i_look) + CHIP_PADDING},
              i_look)) {
        i_dispatch.send(QuickPressed{group->id, command.id});
      }
      ImGui::PopID();
    }
    ImGui::SetCursorPos(ImVec2(width - CLOSE_WIDTH - QUICK_PADDING, top));
    if (ui::Button::draw(
            {.id = "close", .icon = ui::ICON_X, .tooltip = "Close the tab"},
            i_look)) {
      i_dispatch.send(TabToggled{group->id});
    }
    ImGui::PopID();
    top += static_cast<float>(placement.lineCount) *
           (ui::CONTROL_HEIGHT + ROW_GAP);
  }
  ImGui::EndChild();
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

  const float quick =
      quickHeight(i_state, ImGui::GetContentRegionAvail().x, i_look);
  const float body = std::max(
      1.0F, ImGui::GetContentRegionAvail().y - ui::STATUS_BAR_HEIGHT - quick);
  ImGui::PushStyleColor(ImGuiCol_ChildBg,
                        packed(i_look, ui::COLOR_TOKEN_TABLE));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
  ImGui::BeginChild("screen-area", ImVec2(0.0F, body));
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
  const bool idle = std::holds_alternative<ShellIdle>(i_state.phase) &&
                    !i_state.restarting && m_screen.blank();
  if (idle) {
    if (i_state.devicesError) {
      if (ui::EmptyState::draw({.id = "unreachable",
                                .message = "adb is not reachable.",
                                .action = "Retry",
                                .note = i_state.devicesError->message},
                               i_look)) {
        i_dispatch.send(RetryPressed{});
      }
    } else {
      const std::string note =
          i_state.chosen ? std::format("Press Start to open the shell of {}.",
                                       *i_state.chosen)
                         : std::string("Choose a device, then press Start.");
      ui::EmptyState::draw({.id = "idle", .message = "No shell", .note = note},
                           i_look);
    }
  } else {
    m_screen.draw(i_state, i_look, i_dispatch);
    if (m_screen.focused()) {
      const ImVec2 first = ImGui::GetWindowPos();
      const ImVec2 size = ImGui::GetWindowSize();
      ImGui::GetWindowDrawList()->AddRect(
          ImVec2(first.x + 1.0F, first.y + 1.0F),
          ImVec2(first.x + size.x - 1.0F, first.y + size.y - 1.0F),
          packed(i_look, ui::COLOR_TOKEN_FOCUS), 0.0F, 1.0F);
    }
  }
  ImGui::EndChild();

  quickBar(i_state, m_dialog, i_look, i_dispatch);
  statusLine(i_state, i_look);
  ImGui::PopStyleVar();
  ImGui::End();
  m_dialog.draw(i_state, i_look, i_dispatch);
}

}  // namespace iv::terminal
