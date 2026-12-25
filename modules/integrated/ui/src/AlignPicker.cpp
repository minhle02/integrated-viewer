#include "iv/integrated/ui/AlignPicker.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include "iv/integrated/app/IntegratedUpdate.h"
#include "iv/ui/Icons.h"
#include "iv/ui/SegmentedControl.h"
#include "iv/ui/Text.h"
#include "iv/ui/Theme.h"

namespace iv::integrated {
namespace {

// In the order of Mirror.
constexpr std::array<std::string_view, MIRROR_MAX> MIRROR_NAMES = {"Mirror 1",
                                                                   "Mirror 2"};

// In the order of PictureAlign.
constexpr std::array<const char*, PICTURE_ALIGN_MAX> ALIGN_ICONS = {
    ui::ICON_ALIGN_HORIZONTAL_JUSTIFY_START,
    ui::ICON_ALIGN_HORIZONTAL_JUSTIFY_CENTER,
    ui::ICON_ALIGN_HORIZONTAL_JUSTIFY_END};

// A line across the panel, with room above and under it.
void divider(const ui::Look& i_look) {
  ImGui::Dummy(ImVec2(0.0F, ui::SPACING_4));
  ImGui::PushStyleColor(
      ImGuiCol_Separator,
      ui::Theme::packed(ui::Theme::color(i_look.theme, ui::COLOR_TOKEN_LINE)));
  ImGui::Separator();
  ImGui::PopStyleColor();
  ImGui::Dummy(ImVec2(0.0F, ui::SPACING_4));
}

}  // namespace

void AlignPicker::draw(const IntegratedState& i_state, const ui::Look& i_look,
                       const mvu::Dispatch<IntegratedMsg>& i_dispatch) {
  divider(i_look);
  ui::Text::draw({.text = "Picture alignment", .kind = ui::TEXT_KIND_HEADER},
                 i_look);
  ImGui::Dummy(ImVec2(0.0F, ui::SPACING_4));

  std::array<std::string, PICTURE_ALIGN_MAX> labels;
  std::array<std::string_view, PICTURE_ALIGN_MAX> views;
  for (size_t index = 0U; index < labels.size(); ++index) {
    labels.at(index) =
        std::format("{}  {}", ALIGN_ICONS.at(index), ALIGNS.at(index).name);
    views.at(index) = labels.at(index);
  }
  // The names in a column, so that the buttons of the rows line up.
  float nameWidth = 0.0F;
  for (const std::string_view name : MIRROR_NAMES) {
    nameWidth = std::max(nameWidth, ui::Text::width({.text = name}, i_look));
  }
  nameWidth += ui::SPACING_12;

  const WidgetSet shown = IntegratedUpdate::widgetsOf(i_state.layout);
  bool first = true;
  for (uint8_t mirror = 0U; mirror < MIRROR_MAX; ++mirror) {
    if (!shown.test(MIRROR_WIDGETS.at(mirror))) {
      continue;
    }
    if (!first) {
      ImGui::Dummy(ImVec2(0.0F, ui::SPACING_4));
    }
    first = false;
    ImGui::PushID(mirror);
    const float left = ImGui::GetCursorPosX();
    ui::Text::draw({.text = MIRROR_NAMES.at(mirror)}, i_look);
    ImGui::SameLine(left + nameWidth, 0.0F);
    if (const auto picked =
            ui::SegmentedControl::draw({.id = "align",
                                        .labels = views,
                                        .chosen = i_state.aligns.at(mirror)},
                                       i_look)) {
      i_dispatch.send(AlignPicked{static_cast<Mirror>(mirror),
                                  static_cast<PictureAlign>(*picked)});
    }
    ImGui::PopID();
  }
}

}  // namespace iv::integrated
