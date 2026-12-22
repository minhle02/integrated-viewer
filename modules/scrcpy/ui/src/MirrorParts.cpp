#include "MirrorParts.h"

#include <imgui.h>
#include <imgui_internal.h>  // PlatformImeData

#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "MirrorIcons.h"
#include "iv/scrcpy/app/MirrorUpdate.h"
#include "iv/scrcpy/core/Letterbox.h"
#include "iv/scrcpy/ui/KeyMap.h"
#include "iv/ui/Button.h"
#include "iv/ui/Dropdown.h"
#include "iv/ui/EmptyState.h"
#include "iv/ui/Icons.h"
#include "iv/ui/Text.h"
#include "iv/ui/Theme.h"
#include "iv/ui/ToggleButton.h"
#include "iv/ui/Toolbar.h"

namespace iv::scrcpy {
namespace {

constexpr float DISPLAY_WIDTH = 220.0F;
constexpr float DEVICE_LIST_WIDTH = 320.0F;
constexpr float ACTION_WIDTH = 72.0F;
constexpr float FOCUS_OFFSET = 3.0F;
constexpr float FOCUS_WIDTH = 2.0F;
constexpr float BANNER_HEIGHT = ui::CONTROL_HEIGHT + ui::SPACING_8;
// An icon button is a little wider than a control is high.
constexpr float ICON_BUTTON_WIDTH = 30.0F;
// The width of the buttons on the right: three buttons, a divider and one more.
constexpr float RIGHT_BLOCK = 4.0F * ICON_BUTTON_WIDTH + 2.0F * ui::SPACING_4 +
                              2.0F * ui::SPACING_12 + 1.0F;
// The button of the overlay is one more, with a gap before it.
constexpr float OVERLAY_BUTTON_BLOCK = ICON_BUTTON_WIDTH + ui::SPACING_4;

// "Display 0 (1920x1200)". With no size known, just "Display 0".
std::string label(const Display& i_display) {
  if (i_display.width == 0U || i_display.height == 0U) {
    return std::format("Display {}", i_display.id);
  }
  return std::format("Display {} ({}x{})", i_display.id, i_display.width,
                     i_display.height);
}

void navButton(const char* const i_id, const char* const i_icon,
               const char* const i_tooltip, const NavButton i_button,
               const bool i_enabled, const ui::Look& i_look,
               const mvu::Dispatch<MirrorMsg>& i_dispatch) {
  if (ui::Button::draw({.id = i_id,
                        .icon = i_icon,
                        .disabled = !i_enabled,
                        .tooltip = i_tooltip},
                       i_look)) {
    i_dispatch.send(NavPressed{i_button});
  }
}

// Words in the middle of the area, one line under the other.
void centered(const std::string_view i_text, const ui::TextKind i_kind,
              const float i_top, const ui::Look& i_look) {
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const float text = ui::Text::width({.text = i_text, .kind = i_kind}, i_look);
  ImGui::SetCursorScreenPos(
      ImVec2(at.x + std::max(0.0F, (width - text) / 2.0F), i_top));
  ui::Text::draw({.text = i_text, .kind = i_kind}, i_look);
  ImGui::SetCursorScreenPos(at);
}

// What the area says while there is no picture.
void placeholder(const MirrorState& i_state, const std::string_view i_idleNote,
                 const ui::Look& i_look,
                 const mvu::Dispatch<MirrorMsg>& i_dispatch) {
  const bool pushing = std::holds_alternative<MirrorPushing>(i_state.phase);
  const bool starting = std::holds_alternative<MirrorStarting>(i_state.phase);
  if (pushing || starting || MirrorParts::isRunning(i_state)) {
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const ImVec2 space = ImGui::GetContentRegionAvail();
    const float step = ui::CONTROL_HEIGHT;
    const float top = at.y + std::max(0.0F, space.y / 2.0F - step * 2.0F);
    const std::string title = std::format(
        "Starting the mirror of {}", i_state.chosen.value_or(std::string()));
    centered(title, ui::TEXT_KIND_NORMAL, top, i_look);
    // Done steps have a check, the one in progress a loader, the rest a circle.
    const std::array<std::string_view, 3> names = {
        "Copy the server", "Start the server", "Connect to the video"};
    const size_t now = pushing ? 0U : (starting ? 1U : 2U);
    for (size_t index = 0U; index < names.size(); ++index) {
      const char* icon = ICON_CIRCLE;
      if (index < now) {
        icon = ui::ICON_CHECK;
      } else if (index == now) {
        icon = ICON_LOADER;
      }
      centered(std::format("{}  {}", icon, names[index]),
               index <= now ? ui::TEXT_KIND_NORMAL : ui::TEXT_KIND_DIM,
               top + step * static_cast<float>(index + 1U) + ui::SPACING_8,
               i_look);
    }
    ImGui::Dummy(space);
    return;
  }
  if (const auto* const stopped = std::get_if<MirrorStopped>(&i_state.phase);
      stopped != nullptr && stopped->error) {
    if (ui::EmptyState::draw(
            {.id = "failed",
             .message = "The mirror did not start.",
             .action = MirrorUpdate::canStart(i_state) ? "Try again" : "",
             .note = stopped->error->message},
            i_look)) {
      i_dispatch.send(StartPressed{});
    }
    return;
  }
  if (i_state.devicesError) {
    if (ui::EmptyState::draw({.id = "unreachable",
                              .message = "adb is not reachable.",
                              .action = "Retry",
                              .note = i_state.devicesError->message},
                             i_look)) {
      i_dispatch.send(RetryPressed{});
    }
    return;
  }
  ui::EmptyState::draw(
      {.id = "idle", .message = "No mirror", .note = i_idleNote}, i_look);
}

// A strip over the top of the picture, once the mirror has ended.
void banner(const MirrorStopped& i_stopped, const ui::Look& i_look) {
  const ImVec2 at = ImGui::GetWindowPos();
  const float width = ImGui::GetWindowWidth();
  ImDrawList& list = *ImGui::GetWindowDrawList();
  list.AddRectFilled(at, ImVec2(at.x + width, at.y + BANNER_HEIGHT),
                     MirrorParts::packed(i_look, ui::COLOR_TOKEN_BAR));
  list.AddLine(ImVec2(at.x, at.y + BANNER_HEIGHT),
               ImVec2(at.x + width, at.y + BANNER_HEIGHT),
               MirrorParts::packed(i_look, ui::COLOR_TOKEN_LINE));
  const ImVec2 saved = ImGui::GetCursorScreenPos();
  ImGui::SetCursorScreenPos(ImVec2(at.x + ui::SPACING_8, at.y + ui::SPACING_4));
  const std::string text =
      i_stopped.error
          ? std::format("The mirror stopped. {}", i_stopped.error->message)
          : std::string("The mirror stopped.");
  ui::Text::draw(
      {.text = text,
       .kind = i_stopped.error ? ui::TEXT_KIND_ERROR : ui::TEXT_KIND_NORMAL,
       .margin = ui::SPACING_8},
      i_look);
  ImGui::SetCursorScreenPos(saved);
}

// The mouse as a finger, the wheel, and the keys, over the picture.
void input(const MirrorState& i_state, const Rect& i_area,
           const mvu::Dispatch<MirrorMsg>& i_dispatch) {
  const VideoSize size = MirrorUpdate::videoSize(i_state);
  const ImVec2 mouse = ImGui::GetMousePos();
  const ScreenPoint at{mouse.x, mouse.y};
  if (MirrorUpdate::swipeOn(i_state) &&
      (ImGui::IsItemHovered() || ImGui::IsItemActive())) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  }
  if (ImGui::IsItemActivated()) {
    // A press starts a touch on the picture only, not on a bar.
    if (const auto point = Letterbox::toVideo(at, i_area, size)) {
      i_dispatch.send(Pointer{TOUCH_ACTION_DOWN, point->x, point->y});
    }
  } else if (ImGui::IsItemActive() && (ImGui::GetIO().MouseDelta.x != 0.0F ||
                                       ImGui::GetIO().MouseDelta.y != 0.0F)) {
    const VideoPoint point = Letterbox::clampToVideo(at, i_area, size);
    i_dispatch.send(Pointer{TOUCH_ACTION_MOVE, point.x, point.y});
  }
  // Also when the window loses the focus: Dear ImGui then lets go of the item.
  if (ImGui::IsItemDeactivated() ||
      (i_state.pressed && !ImGui::IsItemActive() &&
       !ImGui::IsMouseDown(ImGuiMouseButton_Left))) {
    const VideoPoint point = Letterbox::clampToVideo(at, i_area, size);
    i_dispatch.send(Pointer{TOUCH_ACTION_UP, point.x, point.y});
  }
  const ImGuiIO& io = ImGui::GetIO();
  if (ImGui::IsItemHovered() &&
      (io.MouseWheel != 0.0F || io.MouseWheelH != 0.0F)) {
    if (const auto point = Letterbox::toVideo(at, i_area, size)) {
      i_dispatch.send(Wheel{point->x, point->y,
                            std::clamp(io.MouseWheelH, -16.0F, 16.0F),
                            std::clamp(io.MouseWheel, -16.0F, 16.0F)});
    }
  }
  if (MirrorUpdate::sendsKeys(i_state) && ImGui::IsItemFocused()) {
    // The system sends typed characters only while text input is on, and the
    // backend turns it on only for a text field. So the screen asks for it as
    // a text field does, each frame that it has the focus.
    ImGuiPlatformImeData& ime = ImGui::GetCurrentContext()->PlatformImeData;
    ime.WantTextInput = true;
    ime.InputPos = ImVec2(i_area.x, i_area.y);
    ime.ViewportId = ImGui::GetMainViewport()->ID;
    for (const Key& key : KeyMap::pressedKeys()) {
      i_dispatch.send(key);
    }
    if (std::string text = KeyMap::typedText(); !text.empty()) {
      i_dispatch.send(TextTyped{std::move(text)});
    }
  }
}

}  // namespace

bool MirrorParts::isRunning(const MirrorState& i_state) {
  return std::holds_alternative<MirrorRunning>(i_state.phase);
}

bool MirrorParts::isStopped(const MirrorState& i_state) {
  return std::holds_alternative<MirrorStopped>(i_state.phase);
}

uint32_t MirrorParts::packed(const ui::Look& i_look,
                             const ui::ColorToken i_token) {
  return ui::Theme::packed(ui::Theme::color(i_look.mode, i_token));
}

void MirrorParts::displayChooser(const MirrorState& i_state,
                                 const ui::Look& i_look,
                                 const mvu::Dispatch<MirrorMsg>& i_dispatch) {
  std::vector<std::string> labels;
  labels.reserve(i_state.displays.size());
  std::optional<size_t> chosen;
  for (const Display& display : i_state.displays) {
    if (display.id == i_state.displayId) {
      chosen = labels.size();
    }
    labels.push_back(label(display));
  }
  std::vector<ui::DropdownOption> options;
  options.reserve(labels.size());
  for (size_t index = 0U; index < labels.size(); ++index) {
    const Display& display = i_state.displays[index];
    options.push_back({.label = labels[index],
                       .chip = display.device
                                   ? std::string_view(*display.device)
                                   : std::string_view{},
                       .chipStrong = display.isBuiltIn()});
  }
  std::string button = "Display";
  if (chosen) {
    button = labels[*chosen];
  }
  const auto picked = ui::Dropdown::draw({.id = "display",
                                          .icon = ui::ICON_MONITOR,
                                          .label = button,
                                          .options = options,
                                          .chosen = chosen,
                                          .empty = "Choose a device first",
                                          .width = DISPLAY_WIDTH,
                                          .listWidth = DEVICE_LIST_WIDTH,
                                          .disabled = i_state.displays.empty()},
                                         i_look);
  if (picked) {
    i_dispatch.send(DisplayChosen{i_state.displays[*picked].id});
  }
}

void MirrorParts::actionButton(const MirrorState& i_state,
                               const ui::Look& i_look,
                               const mvu::Dispatch<MirrorMsg>& i_dispatch) {
  const bool active = MirrorUpdate::isActive(i_state);
  const bool unreachable = !active && i_state.devicesError.has_value();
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
                               .disabled = !MirrorUpdate::canStart(i_state),
                               .width = ACTION_WIDTH},
                              i_look)) {
    i_dispatch.send(StartPressed{});
  }
}

void MirrorParts::swipeButton(const MirrorState& i_state,
                              const ui::Look& i_look,
                              const mvu::Dispatch<MirrorMsg>& i_dispatch) {
  ImGui::SameLine();
  const float middle = (ImGui::GetWindowWidth() - ICON_BUTTON_WIDTH) / 2.0F;
  ImGui::SetCursorPosX(
      std::max(ImGui::GetCursorPosX() + ui::SPACING_12, middle));
  if (ui::ToggleButton::draw(
          {.id = "swipe",
           .label = ICON_HAND,
           .on = MirrorUpdate::swipeOn(i_state),
           .tooltip = "Three-finger swipe: the next drag on the screen",
           .disabled = !isRunning(i_state)},
          i_look)) {
    i_dispatch.send(SwipeToggled{});
  }
}

void MirrorParts::rightButtons(const MirrorState& i_state,
                               const bool i_hasOverlay, const ui::Look& i_look,
                               const mvu::Dispatch<MirrorMsg>& i_dispatch) {
  ImGui::SameLine();
  const float right = std::max(
      ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - RIGHT_BLOCK -
                                  (i_hasOverlay ? OVERLAY_BUTTON_BLOCK : 0.0F) -
                                  ui::SPACING_8);
  ImGui::SetCursorPosX(right);
  const bool running = isRunning(i_state);
  navButton("back", ICON_CHEVRON_LEFT, "Back", NAV_BUTTON_BACK, running, i_look,
            i_dispatch);
  ImGui::SameLine(0.0F, ui::SPACING_4);
  navButton("home", ICON_CIRCLE, "Home", NAV_BUTTON_HOME, running, i_look,
            i_dispatch);
  ImGui::SameLine(0.0F, ui::SPACING_4);
  navButton("recents", ui::ICON_SQUARE, "Recent apps", NAV_BUTTON_RECENTS,
            running, i_look, i_dispatch);
  ui::Toolbar::divider(i_look);
  if (ui::ToggleButton::draw(
          {.id = "keyboard",
           .label = i_state.keyboardOn ? ICON_KEYBOARD : ICON_KEYBOARD_OFF,
           .on = i_state.keyboardOn,
           .tooltip = i_state.keyboardOn ? "Keyboard input to the device: on"
                                         : "Keyboard input to the device: off"},
          i_look)) {
    i_dispatch.send(KeyboardToggled{});
  }
  if (i_hasOverlay) {
    ImGui::SameLine(0.0F, ui::SPACING_4);
    if (ui::ToggleButton::draw({.id = "panel",
                                .label = ICON_PANEL_LEFT,
                                .on = i_state.panelOpen,
                                .tooltip = "Plugins"},
                               i_look)) {
      i_dispatch.send(PanelToggled{});
    }
  }
}

Rect MirrorParts::area(const MirrorState& i_state, Screen& o_screen,
                       const std::string_view i_idleNote, const float i_height,
                       const ui::Look& i_look,
                       const mvu::Dispatch<MirrorMsg>& i_dispatch) {
  ImGui::PushStyleColor(ImGuiCol_ChildBg,
                        packed(i_look, ui::COLOR_TOKEN_TABLE));
  ImGui::BeginChild("mirror-area", ImVec2(0.0F, i_height));
  ImGui::PopStyleColor();
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const ImVec2 space = ImGui::GetContentRegionAvail();
  const Rect area{origin.x, origin.y, space.x, space.y};
  if (i_state.videoWidth == 0U) {
    o_screen.hide();
    placeholder(i_state, i_idleNote, i_look, i_dispatch);
  } else {
    const Rect picture = Letterbox::fit(area, MirrorUpdate::videoSize(i_state));
    o_screen.draw(picture, isStopped(i_state));
    ImGui::InvisibleButton("screen", space);
    input(i_state, area, i_dispatch);
    if (i_state.keyboardOn && isRunning(i_state) && ImGui::IsItemFocused()) {
      ImGui::GetWindowDrawList()->AddRect(
          ImVec2(picture.x - FOCUS_OFFSET, picture.y - FOCUS_OFFSET),
          ImVec2(picture.x + picture.width + FOCUS_OFFSET,
                 picture.y + picture.height + FOCUS_OFFSET),
          packed(i_look, ui::COLOR_TOKEN_FOCUS), 0.0F, FOCUS_WIDTH);
    }
    if (const auto* const stopped =
            std::get_if<MirrorStopped>(&i_state.phase)) {
      banner(*stopped, i_look);
    }
  }
  ImGui::EndChild();
  return area;
}

}  // namespace iv::scrcpy
