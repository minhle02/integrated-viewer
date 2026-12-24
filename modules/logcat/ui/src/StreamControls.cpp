#include "iv/logcat/ui/StreamControls.h"

#include <imgui.h>

#include "iv/logcat/app/stream/StreamUpdate.h"
#include "iv/ui/Button.h"
#include "iv/ui/Icons.h"
#include "iv/ui/ToggleButton.h"

namespace iv::logcat {
namespace {

// Start, Stop and Retry take the same place.
constexpr float ACTION_WIDTH = 72.0F;
// As wide as the action and pause buttons.
constexpr float NEW_WINDOW_WIDTH = 104.0F;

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
  const ImVec2 start = ImGui::GetCursorScreenPos();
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
  if (!i_input.newWindow) {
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
