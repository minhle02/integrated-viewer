#include "iv/ui/ContextMenu.h"

#include <imgui.h>
#include <imgui_internal.h>  // ClosePopupToLevel, BringWindowToDisplayFront

#include <algorithm>
#include <cmath>
#include <vector>

#include "Draw.h"

namespace iv::ui {
namespace {

constexpr float LEAST_WIDTH = 220.0F;
// The line between two groups, with the room above and below it.
constexpr float SEPARATOR_HEIGHT = SPACING_8 + 1.0F;
// Between a label and what is at the right of it.
constexpr float RIGHT_GAP = SPACING_24;
// The arrow of an item with a sub-menu.
constexpr float ARROW_WIDTH = 4.0F;
constexpr float ARROW_HEIGHT = 8.0F;
// Kept in the menu's storage, which ImGui wants as an int.
constexpr int NONE_OPEN = -1;

float widthOf(const std::span<const MenuItem> i_items, const Look& i_look) {
  float widest = LEAST_WIDTH;
  for (const MenuItem& entry : i_items) {
    float width =
        SPACING_12 + Draw::width(i_look.fonts.text, entry.label) + SPACING_12;
    if (!entry.items.empty()) {
      width += RIGHT_GAP + ARROW_WIDTH;
    } else if (!entry.shortcut.empty()) {
      width += RIGHT_GAP + Draw::width(i_look.fonts.text, entry.shortcut);
    }
    widest = std::max(widest, width);
  }
  return std::ceil(widest);
}

float heightOf(const std::span<const MenuItem> i_items) {
  float height = 2.0F * SPACING_4;
  for (const MenuItem& entry : i_items) {
    height += CONTROL_HEIGHT + (entry.separated ? SEPARATOR_HEIGHT : 0.0F);
  }
  return height;
}

void separator(const float i_width, const Look& i_look) {
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float y = at.y + SPACING_4;
  Draw::fill({ImVec2(at.x, y), ImVec2(at.x + i_width, y + 1.0F)},
             Draw::color(i_look, COLOR_TOKEN_LINE));
  ImGui::Dummy(ImVec2(i_width, SEPARATOR_HEIGHT));
}

// One line of the menu, and what the mouse did with it.
struct Line {
  Rect area;
  bool hovered = false;
  bool clicked = false;
};

// i_lit draws it as under the mouse: its sub-menu is open.
Line item(const MenuItem& i_item, const float i_width, const bool i_lit,
          const Look& i_look) {
  const Press press = Draw::press("item", ImVec2(i_width, CONTROL_HEIGHT));
  // An open sub-menu keeps the mouse from the menu under it, whose items must
  // still see the mouse, to open another.
  const bool hovered =
      press.hovered ||
      (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByPopup) &&
       ImGui::IsMouseHoveringRect(press.area.min, press.area.max));
  const bool usable = !i_item.disabled;
  if (usable && (hovered || i_lit)) {
    Draw::fill(press.area, Draw::color(i_look, COLOR_TOKEN_SELECTED));
  }
  const Rect inside{ImVec2(press.area.min.x + SPACING_12, press.area.min.y),
                    ImVec2(press.area.max.x - SPACING_12, press.area.max.y)};
  Draw::text(inside, {i_item.label, i_look.fonts.text,
                      Draw::color(i_look, usable ? COLOR_TOKEN_TEXT
                                                 : COLOR_TOKEN_FAINT)});
  if (!i_item.items.empty()) {
    const float x = inside.max.x - ARROW_WIDTH;
    const float y = (inside.min.y + inside.max.y) / 2.0F;
    ImGui::GetWindowDrawList()->AddTriangleFilled(
        ImVec2(x, y - (ARROW_HEIGHT / 2.0F)), ImVec2(x + ARROW_WIDTH, y),
        ImVec2(x, y + (ARROW_HEIGHT / 2.0F)),
        Draw::color(i_look, usable ? COLOR_TOKEN_DIM : COLOR_TOKEN_FAINT));
  } else if (!i_item.shortcut.empty()) {
    Draw::text(inside,
               {i_item.shortcut, i_look.fonts.text,
                Draw::color(i_look, COLOR_TOKEN_DIM), TEXT_ALIGN_RIGHT});
  }
  return {press.area, hovered, usable && press.clicked};
}

// What the mouse did in a list of items.
struct ListResult {
  std::optional<size_t> hovered;
  std::optional<size_t> clicked;
  std::vector<Rect> areas;  // of each item
};

ListResult list(const std::span<const MenuItem> i_items,
                const std::optional<size_t> i_lit, const Look& i_look) {
  const float width = widthOf(i_items, i_look);
  ListResult result;
  result.areas.reserve(i_items.size());
  for (size_t index = 0U; index < i_items.size(); ++index) {
    const MenuItem& entry = i_items[index];
    if (entry.separated) {
      separator(width, i_look);
    }
    ImGui::PushID(static_cast<int>(index));
    const Line line = item(entry, width, i_lit == index, i_look);
    ImGui::PopID();
    result.areas.push_back(line.area);
    if (line.hovered) {
      result.hovered = index;
    }
    if (line.clicked) {
      result.clicked = index;
    }
  }
  return result;
}

// Whether the sub-menu of i_item goes to the left of i_area, for want of room
// at the right.
bool opensLeft(const MenuItem& i_item, const Rect& i_area, const Look& i_look) {
  const ImGuiViewport& screen = *ImGui::GetMainViewport();
  return i_area.max.x + widthOf(i_item.items, i_look) >
         screen.WorkPos.x + screen.WorkSize.x;
}

// The sub-menu of the item at i_area, beside it. What was chosen in it.
std::optional<size_t> subMenu(const MenuItem& i_item, const Rect& i_area,
                              const Look& i_look) {
  const ImGuiViewport& screen = *ImGui::GetMainViewport();
  const float x = opensLeft(i_item, i_area, i_look)
                      ? std::max(screen.WorkPos.x,
                                 i_area.min.x - widthOf(i_item.items, i_look))
                      : i_area.max.x;
  // Its first item level with the item, and all of it on the screen.
  const float lowest =
      screen.WorkPos.y + screen.WorkSize.y - heightOf(i_item.items);
  const float y =
      std::max(screen.WorkPos.y, std::min(i_area.min.y - SPACING_4, lowest));
  ImGui::SetNextWindowPos(ImVec2(x, y));
  if (!ImGui::IsPopupOpen("sub")) {
    ImGui::OpenPopup("sub");
  }
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, SPACING_4));
  ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, Draw::popupCorner(i_look));
  // The menu keeps the keyboard, and with it the mouse over its items.
  const bool shown =
      ImGui::BeginPopup("sub", ImGuiWindowFlags_NoFocusOnAppearing);
  ImGui::PopStyleVar(2);
  if (!shown) {
    return std::nullopt;
  }
  // Without the focus, it would stay behind a window focused since it was
  // last open.
  if (ImGui::IsWindowAppearing()) {
    ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
  }
  const ListResult result = list(i_item.items, std::nullopt, i_look);
  ImGui::EndPopup();
  return result.clicked;
}

// Closes a sub-menu of the popup being drawn, if one is open.
void closeSubMenu() {
  const ImGuiContext& context = *ImGui::GetCurrentContext();
  if (context.OpenPopupStack.Size > context.BeginPopupStack.Size) {
    ImGui::ClosePopupToLevel(context.BeginPopupStack.Size, false);
  }
}

}  // namespace

ContextMenuResult ContextMenu::draw(const ContextMenuSpec& i_spec,
                                    const Look& i_look) {
  if (i_spec.open && !i_spec.items.empty()) {
    ImGui::OpenPopup(i_spec.id);
  }
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, SPACING_4));
  ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, Draw::popupCorner(i_look));
  const bool shown = ImGui::BeginPopup(i_spec.id);
  ImGui::PopStyleVar(2);
  if (!shown) {
    return {};
  }
  ContextMenuResult result;
  result.visible = true;
  const std::span<const MenuItem> items = i_spec.items;

  // The item whose sub-menu is open, if any.
  ImGuiStorage& storage = *ImGui::GetStateStorage();
  const ImGuiID openKey = ImGui::GetID("open sub-menu");
  int open = i_spec.open ? NONE_OPEN : storage.GetInt(openKey, NONE_OPEN);
  if (open >= static_cast<int>(items.size()) ||
      (open != NONE_OPEN && items[static_cast<size_t>(open)].items.empty())) {
    open = NONE_OPEN;  // the items have changed
  }

  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0F, 0.0F));
  const ListResult top =
      list(items,
           open == NONE_OPEN ? std::nullopt
                             : std::optional(static_cast<size_t>(open)),
           i_look);
  if (top.clicked) {
    if (items[*top.clicked].items.empty()) {
      result.chosen = top.clicked;
    } else {
      open = static_cast<int>(*top.clicked);
    }
  }
  if (top.hovered && static_cast<int>(*top.hovered) != open) {
    // On the way to the open sub-menu, the mouse may cross other items.
    bool towardOpen = false;
    if (open != NONE_OPEN) {
      const auto at = static_cast<size_t>(open);
      const float moved = ImGui::GetIO().MouseDelta.x;
      towardOpen = opensLeft(items[at], top.areas[at], i_look) ? moved < 0.0F
                                                               : moved > 0.0F;
    }
    if (!towardOpen) {
      const MenuItem& hovered = items[*top.hovered];
      open = hovered.items.empty() || hovered.disabled
                 ? NONE_OPEN
                 : static_cast<int>(*top.hovered);
    }
  }
  if (open != NONE_OPEN && !result.chosen) {
    const auto at = static_cast<size_t>(open);
    ImGui::PushID(open);
    const std::optional<size_t> inside =
        subMenu(items[at], top.areas[at], i_look);
    ImGui::PopID();
    if (inside) {
      result.chosen = at;
      result.chosenInside = inside;
    }
  } else if (open == NONE_OPEN) {
    closeSubMenu();
  }
  storage.SetInt(openKey, open);
  ImGui::PopStyleVar();

  if (result.chosen || items.empty() ||
      ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndPopup();
  return result;
}

}  // namespace iv::ui
