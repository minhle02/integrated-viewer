#include "iv/integrated/ui/Rail.h"

#include <imgui.h>

#include <array>
#include <cstddef>
#include <optional>
#include <string>

#include "iv/ui/Icons.h"
#include "iv/ui/RailItem.h"
#include "iv/ui/Theme.h"

namespace iv::integrated {
namespace {

struct PageItem {
  const char* id;
  const char* icon;
  const char* label;
  const char* tooltip;
};

// In the order of the pages.
constexpr std::array<PageItem, PAGE_MAX> ITEMS{{
    {"page-integrated", ui::ICON_LAYOUT_DASHBOARD, "Integrated",
     "Integrated (Ctrl+1, ⌘1 on macOS)"},
    {"page-logcat", ui::ICON_SCROLL_TEXT, "Logcat",
     "Logcat (Ctrl+2, ⌘2 on macOS)"},
}};

uint32_t packed(const ui::Look& i_look, const ui::ColorToken i_token) {
  return ui::Theme::packed(ui::Theme::color(i_look.theme, i_token));
}

}  // namespace

std::optional<size_t> Rail::draw(
    const Page i_page, const std::span<const RailButton> i_buttons,
    const ui::Look& i_look, const mvu::Dispatch<IntegratedMsg>& i_dispatch) {
  const float height = ImGui::GetContentRegionAvail().y;
  ImGui::BeginChild("rail", ImVec2(ui::RAIL_WIDTH, height));
  const ImVec2 at = ImGui::GetCursorScreenPos();
  ImDrawList& paint = *ImGui::GetWindowDrawList();
  paint.AddRectFilled(at, ImVec2(at.x + ui::RAIL_WIDTH, at.y + height),
                      packed(i_look, ui::COLOR_TOKEN_BAR));
  paint.AddRectFilled(ImVec2(at.x + ui::RAIL_WIDTH - 1.0F, at.y),
                      ImVec2(at.x + ui::RAIL_WIDTH, at.y + height),
                      packed(i_look, ui::COLOR_TOKEN_LINE));
  for (size_t index = 0U; index < ITEMS.size(); ++index) {
    const PageItem& item = ITEMS[index];
    const auto page = static_cast<Page>(index);
    // Room above the first item, and between the others.
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() +
                         (index == 0U ? ui::SPACING_4 : ui::SPACING_2));
    if (ui::RailItem::draw({.id = item.id,
                            .icon = item.icon,
                            .label = item.label,
                            .on = page == i_page,
                            .tooltip = item.tooltip},
                           i_look) &&
        page != i_page) {
      i_dispatch.send(PagePicked{page});
    }
  }
  // The buttons of the app, set apart from the pages.
  std::optional<size_t> pressed;
  for (size_t index = 0U; index < i_buttons.size(); ++index) {
    const RailButton& button = i_buttons[index];
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() +
                         (index == 0U ? ui::SPACING_16 : ui::SPACING_2));
    const std::string id = "rail-button-" + std::to_string(index);
    if (ui::RailItem::draw({.id = id.c_str(),
                            .icon = button.icon,
                            .label = button.title,
                            .on = false,
                            .tooltip = button.title},
                           i_look)) {
      pressed = index;
    }
  }
  ImGui::EndChild();
  return pressed;
}

}  // namespace iv::integrated
