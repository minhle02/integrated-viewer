#include "iv/ui/SelectableText.h"

#include <imgui.h>
#include <imgui_internal.h>  // a field's state, its wrapping, its focus

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>

#include "iv/ui/ContextMenu.h"

namespace iv::ui {
namespace {

// Kept in the storage of the text, which Dear ImGui wants as an int: no
// selection at the right-click that opened the menu.
constexpr int NO_SELECTION = -1;

// The lines that a field of Dear ImGui wraps i_text into, at i_wrap, in the
// font pushed. The steps are those of the field itself, so that it needs no
// scrollbar.
size_t linesOf(const std::string& i_text, const float i_wrap) {
  ImFont* const font = ImGui::GetFont();
  const float size = ImGui::GetFontSize();
  const char* const end = i_text.data() + i_text.size();
  size_t lines = 0U;
  // At the end, *at is the string's terminating zero.
  for (const char* at = i_text.data(); at < end;
       at = (*at == '\n') ? at + 1 : at) {
    ++lines;
    at = ImFontCalcWordWrapPositionEx(font, size, at, end, i_wrap,
                                      ImDrawTextFlags_WrapKeepBlanks);
  }
  // A line break at the end starts a line with nothing on it.
  if (!i_text.empty() && i_text.back() == '\n') {
    ++lines;
  }
  return std::max<size_t>(1U, lines);
}

// What the menu's Copy takes: the part that was selected at the right-click,
// or all of i_text.
std::string copied(const std::string& i_text, const int i_from,
                   const int i_to) {
  if (i_from == NO_SELECTION || i_to == NO_SELECTION) {
    return i_text;
  }
  // The text may have changed since the right-click.
  const size_t from = std::min(i_text.size(), static_cast<size_t>(i_from));
  const size_t to = std::min(i_text.size(), static_cast<size_t>(i_to));
  return to > from ? i_text.substr(from, to - from) : i_text;
}

}  // namespace

float SelectableText::width(const SelectableTextSpec& i_spec,
                            const Look& i_look) {
  const FontRef& font = i_spec.monospace ? i_look.fonts.log : i_look.fonts.text;
  ImGui::PushFont(font.font, font.size);
  const float text =
      ImGui::CalcTextSize(i_spec.text.data(),
                          i_spec.text.data() + i_spec.text.size())
          .x;
  ImGui::PopFont();
  // With the room the field keeps for a scrollbar, and to spare, so that text
  // that just fits is not wrapped.
  return std::ceil(text + ImGui::GetStyle().ScrollbarSize + 1.0F);
}

void SelectableText::draw(const SelectableTextSpec& i_spec,
                          const Look& i_look) {
  const FontRef& font = i_spec.monospace ? i_look.fonts.log : i_look.fonts.text;
  // Dear ImGui wants the text ended by a zero. It does not change the text.
  std::string text(i_spec.text);

  ImGui::PushID(i_spec.id);
  const float width =
      i_spec.width > 0.0F ? i_spec.width : ImGui::GetContentRegionAvail().x;
  ImGui::PushFont(font.font, font.size);
  const float line = ImGui::GetFontSize();
  const float above = (CONTROL_HEIGHT - line) / 2.0F;
  // The field keeps room for a scrollbar at the right, which it never shows,
  // as all the lines are in its height.
  const float wrap = std::max(1.0F, width - ImGui::GetStyle().ScrollbarSize);
  const float lines = static_cast<float>(linesOf(text, wrap));
  const float height = std::ceil((lines * line) + (2.0F * above));

  // A field without its frame, its border or its cursor, so it looks like
  // text.
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0F, above));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0F);
  constexpr ImU32 NONE = IM_COL32(0, 0, 0, 0);
  constexpr std::array<ImGuiCol, 4> HIDDEN = {
      ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive,
      ImGuiCol_InputTextCursor};
  for (const ImGuiCol color : HIDDEN) {
    ImGui::PushStyleColor(color, NONE);
  }
  const auto flags = static_cast<ImGuiInputTextFlags>(
      static_cast<uint32_t>(ImGuiInputTextFlags_ReadOnly) |
      static_cast<uint32_t>(ImGuiInputTextFlags_WordWrap) |
      static_cast<uint32_t>(ImGuiInputTextFlags_NoUndoRedo));
  ImGui::InputTextMultiline("##text", text.data(), text.size() + 1U,
                            ImVec2(width, height), flags);
  const ImGuiID id = ImGui::GetItemID();
  // The field is a window of its own, inside this one.
  const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
                       ImGui::IsMouseHoveringRect(ImGui::GetItemRectMin(),
                                                  ImGui::GetItemRectMax());
  ImGui::PopStyleColor(static_cast<int>(HIDDEN.size()));
  ImGui::PopStyleVar(2);
  ImGui::PopFont();

  // On release, as in the tables, so that a right-click elsewhere first closes
  // the menu there is.
  const bool menuWanted =
      hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Right);
  ImGuiStorage& storage = *ImGui::GetStateStorage();
  const ImGuiID fromKey = ImGui::GetID("##from");
  const ImGuiID toKey = ImGui::GetID("##to");
  if (menuWanted) {
    const ImGuiInputTextState* const state = ImGui::GetInputTextState(id);
    const bool selected =
        ImGui::GetActiveID() == id && state != nullptr && state->HasSelection();
    // The menu takes the focus as it opens, which would make the field let
    // go, and Dear ImGui shows the selection of an active field only. So the
    // field stays active, and lets go at the next click, as without the menu.
    if (selected) {
      ImGui::GetCurrentContext()->ActiveIdNoClearOnFocusLoss = true;
    }
    // The click on Copy makes the field let go before the menu tells of it, so
    // the selection is kept as it was. The ends are in the order the user
    // dragged.
    storage.SetInt(fromKey, selected ? std::min(state->GetSelectionStart(),
                                                state->GetSelectionEnd())
                                     : NO_SELECTION);
    storage.SetInt(toKey, selected ? std::max(state->GetSelectionStart(),
                                              state->GetSelectionEnd())
                                   : NO_SELECTION);
  }
  const std::array<MenuItem, 1> items = {
      {{.label = "Copy",
        .shortcut = ImGui::GetIO().ConfigMacOSXBehaviors ? "⌘C" : "Ctrl+C"}}};
  const ContextMenuResult menu = ContextMenu::draw(
      {.id = "menu", .open = menuWanted, .items = items}, i_look);
  if (menu.chosen) {
    ImGui::SetClipboardText(copied(text, storage.GetInt(fromKey, NO_SELECTION),
                                   storage.GetInt(toKey, NO_SELECTION))
                                .c_str());
  }
  ImGui::PopID();
}

}  // namespace iv::ui
