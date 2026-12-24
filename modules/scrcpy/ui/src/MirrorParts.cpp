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
// The button of the panel, and that of the overlay, are one more each, with a
// gap before it.
constexpr float OVERLAY_BUTTON_BLOCK = ICON_BUTTON_WIDTH + ui::SPACING_4;
// The box of the overlay's note.
constexpr float NOTE_HEIGHT = 18.0F;
constexpr float NOTE_RADIUS = 3.0F;
constexpr float NOTE_ICON = 12.0F;
constexpr const char* ESCAPE_KEY = "Esc";
// Android's keycode of Esc.
constexpr uint32_t ESCAPE_KEYCODE = 111U;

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

// The mouse as a finger, the wheel, and the keys, over the picture. The overlay
// sees each event of the mouse first, and may keep it from the device.
void input(const MirrorState& i_state, const Rect& i_area,
           const Rect& i_picture, Overlay* const o_overlay,
           const mvu::Dispatch<MirrorMsg>& i_dispatch) {
  const VideoSize size = MirrorUpdate::videoSize(i_state);
  const ImVec2 mouse = ImGui::GetMousePos();
  const ScreenPoint at{mouse.x, mouse.y};
  const auto taken = [&](const OverlayInput i_kind, const float i_steps) {
    return o_overlay != nullptr &&
           o_overlay->pointer({i_kind, at, i_picture, i_steps});
  };
  const ImGuiIO& io = ImGui::GetIO();
  if (ImGui::IsItemHovered() && !ImGui::IsItemActive() &&
      (io.MouseDelta.x != 0.0F || io.MouseDelta.y != 0.0F)) {
    taken(OVERLAY_INPUT_HOVER, 0.0F);
  }
  if (MirrorUpdate::swipeOn(i_state) &&
      (ImGui::IsItemHovered() || ImGui::IsItemActive())) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  }
  if (ImGui::IsItemActivated()) {
    // A press starts a touch on the picture only, not on a bar.
    if (const auto point = Letterbox::toVideo(at, i_area, size);
        point && !taken(OVERLAY_INPUT_PRESS, 0.0F)) {
      i_dispatch.send(Pointer{TOUCH_ACTION_DOWN, point->x, point->y});
    }
  } else if (ImGui::IsItemActive() &&
             (io.MouseDelta.x != 0.0F || io.MouseDelta.y != 0.0F)) {
    if (!taken(OVERLAY_INPUT_MOVE, 0.0F)) {
      const VideoPoint point = Letterbox::clampToVideo(at, i_area, size);
      i_dispatch.send(Pointer{TOUCH_ACTION_MOVE, point.x, point.y});
    }
  }
  // Also when the window loses the focus: Dear ImGui then lets go of the item.
  if (ImGui::IsItemDeactivated() ||
      (i_state.pressed && !ImGui::IsItemActive() &&
       !ImGui::IsMouseDown(ImGuiMouseButton_Left))) {
    if (!taken(OVERLAY_INPUT_RELEASE, 0.0F)) {
      const VideoPoint point = Letterbox::clampToVideo(at, i_area, size);
      i_dispatch.send(Pointer{TOUCH_ACTION_UP, point.x, point.y});
    }
  }
  if (ImGui::IsItemHovered() &&
      (io.MouseWheel != 0.0F || io.MouseWheelH != 0.0F)) {
    // The plugins count steps as ui.mouse() does: down is positive.
    if (const auto point = Letterbox::toVideo(at, i_area, size);
        point && !taken(OVERLAY_INPUT_WHEEL,
                        -std::clamp(io.MouseWheel, -16.0F, 16.0F))) {
      i_dispatch.send(Wheel{point->x, point->y,
                            std::clamp(io.MouseWheelH, -16.0F, 16.0F),
                            std::clamp(io.MouseWheel, -16.0F, 16.0F)});
    }
  }
  // Esc ends a capture of the plugins, and then does not go to the device.
  const bool escaped = o_overlay != nullptr &&
                       ImGui::IsKeyPressed(ImGuiKey_Escape, false) &&
                       !io.WantTextInput && o_overlay->escape();
  if (MirrorUpdate::sendsKeys(i_state) && ImGui::IsItemFocused()) {
    // The system sends typed characters only while text input is on, and the
    // backend turns it on only for a text field. So the screen asks for it as
    // a text field does, each frame that it has the focus.
    ImGuiPlatformImeData& ime = ImGui::GetCurrentContext()->PlatformImeData;
    ime.WantTextInput = true;
    ime.InputPos = ImVec2(i_area.x, i_area.y);
    ime.ViewportId = ImGui::GetMainViewport()->ID;
    for (const Key& key : KeyMap::pressedKeys()) {
      if (!(escaped && key.androidKeycode == ESCAPE_KEYCODE)) {
        i_dispatch.send(key);
      }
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

OverlayFrame MirrorParts::overlayFrame(const MirrorState& i_state) {
  const VideoSize display = MirrorUpdate::displaySize(i_state);
  return {.enabled = isRunning(i_state),
          .panelOpen = i_state.panelOpen,
          .overlayShown = i_state.overlayShown,
          .displayWidth = display.width,
          .displayHeight = display.height};
}

bool MirrorParts::isStopped(const MirrorState& i_state) {
  return std::holds_alternative<MirrorStopped>(i_state.phase);
}

uint32_t MirrorParts::packed(const ui::Look& i_look,
                             const ui::ColorToken i_token) {
  return ui::Theme::packed(ui::Theme::color(i_look.theme, i_token));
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
  // The display picked; one that the device does not list now, such as one
  // that comes later; or none.
  std::string button = "Display";
  if (chosen) {
    button = labels[*chosen];
  } else if (i_state.displayId && !i_state.displays.empty()) {
    button = std::format("Display {}, not on the device", *i_state.displayId);
  } else if (!i_state.displayId && !i_state.displays.empty()) {
    button = "Choose a display";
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
  } else if (ui::Button::draw(
                 {.id = "action",
                  .icon = ui::ICON_PLAY,
                  .label = "Start",
                  .disabled = !MirrorUpdate::canStart(i_state),
                  .tooltip = i_state.chosen ? MirrorUpdate::startBlock(i_state)
                                            : std::string_view{},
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
                               const Overlay* const i_overlay,
                               const ui::Look& i_look,
                               const mvu::Dispatch<MirrorMsg>& i_dispatch) {
  ImGui::SameLine();
  const bool panel = i_overlay != nullptr;
  const bool layers = panel && i_overlay->hasOverlay();
  const float extra = (panel ? OVERLAY_BUTTON_BLOCK : 0.0F) +
                      (layers ? OVERLAY_BUTTON_BLOCK : 0.0F);
  const float right =
      std::max(ImGui::GetCursorPosX(),
               ImGui::GetWindowWidth() - RIGHT_BLOCK - extra - ui::SPACING_8);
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
  if (panel) {
    ImGui::SameLine(0.0F, ui::SPACING_4);
    if (ui::ToggleButton::draw({.id = "panel",
                                .label = ICON_PANEL_LEFT,
                                .on = i_state.panelOpen,
                                .tooltip = "Plugins"},
                               i_look)) {
      i_dispatch.send(PanelToggled{});
    }
  }
  if (layers) {
    ImGui::SameLine(0.0F, ui::SPACING_4);
    if (ui::ToggleButton::draw(
            {.id = "overlay",
             .label = ICON_LAYERS,
             .on = i_state.overlayShown,
             .tooltip = i_state.overlayShown ? "Hide the plugins' drawing"
                                             : "Show the plugins' drawing"},
            i_look)) {
      i_dispatch.send(OverlayToggled{});
    }
  }
}

void MirrorParts::overlayNote(const std::string_view i_text,
                              const ui::Look& i_look) {
  const ui::FontRef font = i_look.fonts.header;
  const auto widthOf = [](const ui::FontRef& i_font,
                          const std::string_view i_s) {
    return i_font.font
        ->CalcTextSizeA(i_font.size, FLT_MAX, 0.0F, i_s.data(),
                        i_s.data() + i_s.size())
        .x;
  };
  const float textWidth = widthOf(font, i_text);
  const float keyWidth = widthOf(font, ESCAPE_KEY) + 2.0F * ui::SPACING_4;
  const float width = ui::SPACING_8 + NOTE_ICON + ui::SPACING_4 + textWidth +
                      ui::SPACING_8 + keyWidth + ui::SPACING_4;
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float top = at.y + (font.size - NOTE_HEIGHT) / 2.0F;
  ImDrawList& list = *ImGui::GetWindowDrawList();
  list.AddRectFilled(ImVec2(at.x, top), ImVec2(at.x + width, top + NOTE_HEIGHT),
                     packed(i_look, ui::COLOR_TOKEN_SELECTED), NOTE_RADIUS);
  list.AddRect(ImVec2(at.x, top), ImVec2(at.x + width, top + NOTE_HEIGHT),
               packed(i_look, ui::COLOR_TOKEN_FOCUS), NOTE_RADIUS);
  const uint32_t text = packed(i_look, ui::COLOR_TOKEN_TEXT);
  float x = at.x + ui::SPACING_8;
  list.AddText(i_look.fonts.text.font, NOTE_ICON,
               ImVec2(x, at.y + (font.size - NOTE_ICON) / 2.0F), text,
               ICON_MOUSE_POINTER);
  x += NOTE_ICON + ui::SPACING_4;
  list.AddText(font.font, font.size, ImVec2(x, at.y), text, i_text.data(),
               i_text.data() + i_text.size());
  x += textWidth + ui::SPACING_8;
  const float keyTop = top + 2.0F;
  list.AddRectFilled(ImVec2(x, keyTop),
                     ImVec2(x + keyWidth, top + NOTE_HEIGHT - 2.0F),
                     packed(i_look, ui::COLOR_TOKEN_RAISED), NOTE_RADIUS);
  list.AddText(font.font, font.size, ImVec2(x + ui::SPACING_4, at.y),
               packed(i_look, ui::COLOR_TOKEN_DIM), ESCAPE_KEY);
  ImGui::Dummy(ImVec2(width, font.size));
}

Rect MirrorParts::area(const MirrorState& i_state, Screen& o_screen,
                       Overlay* const o_overlay,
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
    input(i_state, area, picture, o_overlay, i_dispatch);
    if (o_overlay != nullptr) {
      const ImVec2 mouse = ImGui::GetMousePos();
      const ScreenPoint at{mouse.x, mouse.y};
      const bool over = ImGui::IsItemHovered() && at.x >= picture.x &&
                        at.y >= picture.y && at.x < picture.x + picture.width &&
                        at.y < picture.y + picture.height;
      o_overlay->paint(picture, over ? std::optional(at) : std::nullopt,
                       i_look);
    }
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
