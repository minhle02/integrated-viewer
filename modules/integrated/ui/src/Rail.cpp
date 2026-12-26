#include "iv/integrated/ui/Rail.h"

#include <imgui.h>

#include <algorithm>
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
  Page page;
  const char* id;
  const char* icon;
  const char* label;
  const char* tooltip;
};

// The pages at the top, in order.
constexpr std::array<PageItem, 2> TOP_ITEMS{{
    {PAGE_INTEGRATED, "page-integrated", ui::ICON_LAYOUT_DASHBOARD,
     "Integrated", "Integrated (Ctrl+1, ⌘1 on macOS)"},
    {PAGE_LOGCAT, "page-logcat", ui::ICON_SCROLL_TEXT, "Logcat",
     "Logcat (Ctrl+2, ⌘2 on macOS)"},
}};

// The gear, always the last item, at the bottom.
constexpr PageItem SETTINGS_ITEM{PAGE_SETTINGS, "page-settings",
                                 ui::ICON_SETTINGS, "Settings",
                                 "Settings (Ctrl+, ⌘, on macOS)"};

// An item of a page. A press on a page that is not shown picks it.
void pageItem(const PageItem& i_item, const Page i_page, const ui::Look& i_look,
              const mvu::Dispatch<IntegratedMsg>& i_dispatch) {
  if (ui::RailItem::draw({.id = i_item.id,
                          .icon = i_item.icon,
                          .label = i_item.label,
                          .on = i_item.page == i_page,
                          .tooltip = i_item.tooltip},
                         i_look) &&
      i_item.page != i_page) {
    i_dispatch.send(PagePicked{i_item.page});
  }
}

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
  for (size_t index = 0U; index < TOP_ITEMS.size(); ++index) {
    // Room above the first item, and between the others.
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() +
                         (index == 0U ? ui::SPACING_4 : ui::SPACING_2));
    pageItem(TOP_ITEMS.at(index), i_page, i_look, i_dispatch);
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
  // The gear sits at the bottom. Buttons that reach it are under it.
  ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY() + ui::SPACING_16,
                                height - ui::RAIL_ITEM_HEIGHT - ui::SPACING_4));
  pageItem(SETTINGS_ITEM, i_page, i_look, i_dispatch);
  ImGui::EndChild();
  return pressed;
}

}  // namespace iv::integrated
