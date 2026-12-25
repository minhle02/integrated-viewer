#include "iv/scrcpy/ui/ScrcpyWidgetView.h"

#include <imgui.h>

#include <format>
#include <string>

#include "MirrorParts.h"
#include "iv/scrcpy/app/MirrorUpdate.h"
#include "iv/ui/Text.h"
#include "iv/ui/Toolbar.h"

namespace iv::scrcpy {
namespace {

// The line of the overlay's note, above the bottom of the area.
constexpr float NOTE_LINE = 14.0F;

// What the area says while the mirror has not been asked for.
std::string idleNote(const MirrorState& i_state) {
  if (i_state.chosen && !MirrorUpdate::startBlock(i_state).empty()) {
    return std::format("Choose a display of {}, then press Start.",
                       *i_state.chosen);
  }
  if (i_state.chosen) {
    return std::format("Press Start to show the screen of {}.",
                       *i_state.chosen);
  }
  return "Choose a device in the bar above.";
}

}  // namespace

ScrcpyWidgetView::ScrcpyWidgetView(Screen& o_screen, Overlay* const o_overlay)
    : m_screen(o_screen), m_overlay(o_overlay) {}

void ScrcpyWidgetView::draw(const MirrorState& i_state, const ui::Look& i_look,
                            const mvu::Dispatch<MirrorMsg>& i_dispatch,
                            const Align i_align) {
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0F, 0.0F));
  ui::Toolbar::begin("mirror-bar", i_look);
  ui::Text::draw({.text = "Scrcpy", .kind = ui::TEXT_KIND_DIM}, i_look);
  ImGui::SameLine(0.0F, ui::SPACING_12);
  MirrorParts::displayChooser(i_state, i_look, i_dispatch);
  ImGui::SameLine(0.0F, ui::SPACING_8);
  MirrorParts::actionButton(i_state, i_look, i_dispatch);
  MirrorParts::swipeButton(i_state, i_look, i_dispatch);
  MirrorParts::rightButtons(i_state, m_overlay, i_look, i_dispatch);
  ui::Toolbar::end();

  const std::string note = idleNote(i_state);
  const Rect area = MirrorParts::area(i_state, m_screen, m_overlay, note, 0.0F,
                                      i_look, i_dispatch, i_align);
  ImGui::PopStyleVar();
  // The widget has no status line: the overlay's note floats at the bottom of
  // the area.
  if (m_overlay != nullptr) {
    if (const auto overlayNote = m_overlay->statusNote()) {
      const ImVec2 saved = ImGui::GetCursorScreenPos();
      ImGui::SetCursorScreenPos(
          ImVec2(area.x + ui::SPACING_8,
                 area.y + area.height - ui::SPACING_8 - NOTE_LINE));
      MirrorParts::overlayNote(*overlayNote, i_look);
      ImGui::SetCursorScreenPos(saved);
    }
  }
  // After the picture, so that it floats over it, kept inside its area.
  if (m_overlay != nullptr) {
    m_overlay->draw(area, MirrorParts::overlayFrame(i_state), i_look);
  }
}

}  // namespace iv::scrcpy
