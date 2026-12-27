#include "iv/integrated/ui/Rail.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "iv/ui/ContextMenu.h"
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

// The height of the items of the plugins' pages, of More, and of the
// buttons, after the top items.
float stepsHeight(const size_t i_pages, const size_t i_buttons) {
  const auto items = static_cast<float>(i_pages + i_buttons);
  float height = items * (ui::RAIL_ITEM_HEIGHT + ui::SPACING_2);
  if (i_pages > 0U) {
    height += ui::SPACING_16;
  }
  if (i_buttons > 0U) {
    height += ui::SPACING_16;
  }
  return height;
}

// The top items of a window whose first page is i_home.
std::span<const PageItem> topItems(const Page i_home) {
  return std::span<const PageItem>(TOP_ITEMS).subspan(
      std::min<size_t>(i_home, TOP_ITEMS.size()));
}

// The height of the top items, with the room above the first and between them.
float topHeight(const Page i_home) {
  const auto items = static_cast<float>(topItems(i_home).size());
  return ui::SPACING_4 + (items * ui::RAIL_ITEM_HEIGHT) +
         ((items - 1.0F) * ui::SPACING_2);
}

// The gear, and the room over it.
constexpr float GEAR_HEIGHT =
    ui::RAIL_ITEM_HEIGHT + ui::SPACING_4 + ui::SPACING_16;

}  // namespace

size_t Rail::fittingPages(const float i_height,
                          const std::span<const RailPage> i_pages,
                          const std::span<const RailButton> i_buttons,
                          const Page i_home) {
  const size_t pages = i_pages.size();
  const size_t buttons = i_buttons.size();
  const float free = i_height - topHeight(i_home) - GEAR_HEIGHT;
  if (stepsHeight(pages, buttons) <= free) {
    return pages;
  }
  // More takes the place of one page.
  size_t fit = 0U;
  while (fit + 1U < pages && stepsHeight(fit + 2U, buttons) <= free) {
    ++fit;
  }
  return fit;
}

std::optional<size_t> Rail::draw(
    const IntegratedState& i_state, const std::span<const RailPage> i_pages,
    const std::span<const RailButton> i_buttons, const ui::Look& i_look,
    const mvu::Dispatch<IntegratedMsg>& i_dispatch) {
  const Page page = i_state.page;
  const float height = ImGui::GetContentRegionAvail().y;
  ImGui::BeginChild("rail", ImVec2(ui::RAIL_WIDTH, height));
  const ImVec2 at = ImGui::GetCursorScreenPos();
  ImDrawList& paint = *ImGui::GetWindowDrawList();
  paint.AddRectFilled(at, ImVec2(at.x + ui::RAIL_WIDTH, at.y + height),
                      packed(i_look, ui::COLOR_TOKEN_BAR));
  paint.AddRectFilled(ImVec2(at.x + ui::RAIL_WIDTH - 1.0F, at.y),
                      ImVec2(at.x + ui::RAIL_WIDTH, at.y + height),
                      packed(i_look, ui::COLOR_TOKEN_LINE));
  const std::span<const PageItem> top = topItems(i_state.home);
  for (size_t index = 0U; index < top.size(); ++index) {
    // Room above the first item, and between the others.
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() +
                         (index == 0U ? ui::SPACING_4 : ui::SPACING_2));
    pageItem(top[index], page, i_look, i_dispatch);
  }
  // The pages of the plugins, set apart from the app's pages.
  const auto shows = [&i_state](const RailPage& i_item) {
    return i_state.page == PAGE_PLUGIN && i_state.pluginPage == i_item.page;
  };
  const size_t fit = fittingPages(height, i_pages, i_buttons, i_state.home);
  for (size_t index = 0U; index < fit; ++index) {
    const RailPage& item = i_pages[index];
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() +
                         (index == 0U ? ui::SPACING_16 : ui::SPACING_2));
    const std::string id = "rail-page-" + std::to_string(index);
    if (ui::RailItem::draw({.id = id.c_str(),
                            .icon = item.icon,
                            .label = item.title,
                            .on = shows(item),
                            .tooltip = item.title},
                           i_look) &&
        !shows(item)) {
      i_dispatch.send(PluginPagePicked{item.page});
    }
  }
  if (fit < i_pages.size()) {
    const std::span<const RailPage> rest = i_pages.subspan(fit);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() +
                         (fit == 0U ? ui::SPACING_16 : ui::SPACING_2));
    const bool open =
        ui::RailItem::draw({.id = "rail-more",
                            .icon = ui::ICON_ELLIPSIS,
                            .label = "More",
                            .on = std::ranges::any_of(rest, shows),
                            .tooltip = "More pages"},
                           i_look);
    std::vector<std::string> labels;
    labels.reserve(rest.size());
    for (const RailPage& item : rest) {
      labels.push_back(item.icon + "  " + item.title);
    }
    std::vector<ui::MenuItem> items;
    items.reserve(rest.size());
    for (const std::string& label : labels) {
      items.push_back({.label = label});
    }
    const ui::ContextMenuResult menu = ui::ContextMenu::draw(
        {.id = "rail-more-menu", .open = open, .items = items}, i_look);
    if (menu.chosen && !shows(rest[*menu.chosen])) {
      i_dispatch.send(PluginPagePicked{rest[*menu.chosen].page});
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
  // The gear sits at the bottom. Buttons that reach it are under it.
  ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY() + ui::SPACING_16,
                                height - ui::RAIL_ITEM_HEIGHT - ui::SPACING_4));
  pageItem(SETTINGS_ITEM, page, i_look, i_dispatch);
  ImGui::EndChild();
  return pressed;
}

}  // namespace iv::integrated
