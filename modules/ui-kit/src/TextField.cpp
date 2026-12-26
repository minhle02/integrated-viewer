#include "iv/ui/TextField.h"

#include <imgui.h>
#include <imgui_internal.h>  // ClearActiveID
#include <imgui_stdlib.h>

#include "Draw.h"

namespace iv::ui {

TextFieldResult TextField::draw(const TextFieldSpec& i_spec,
                                const Look& i_look) {
  // Dear ImGui edits the text it is given, and takes input methods too, so
  // typing Korean works as in any of its fields.
  std::string text(i_spec.value);
  const std::string hint(i_spec.hint);
  const FontRef& font = i_spec.monospace ? i_look.fonts.log : i_look.fonts.text;

  ImGui::PushID(i_spec.id);
  ImGui::BeginGroup();
  const float width =
      i_spec.width > 0.0F ? i_spec.width : ImGui::GetContentRegionAvail().x;
  ImGui::SetNextItemWidth(width);
  ImGui::PushFont(font.font, font.size);
  // As high as the other controls, whichever font it has.
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                      ImVec2(SPACING_8, (CONTROL_HEIGHT - font.size) / 2.0F));
  TextFieldResult result;
  // Enter adds a line to a field of many lines.
  const bool multiline = i_spec.height > 0.0F;
  auto flags = static_cast<ImGuiInputTextFlags>(
      multiline ? ImGuiInputTextFlags_None
                : ImGuiInputTextFlags_EnterReturnsTrue);
  // Dear ImGui gives the keyboard to a field in the frame after it was asked
  // to, so the wish to select its text is kept until the field has it.
  ImGuiStorage& storage = *ImGui::GetStateStorage();
  const ImGuiID selecting = ImGui::GetID("##selecting");
  if (i_spec.focus) {
    // A field that has the keyboard already lets go of it first, so that it
    // takes it as a new one.
    ImGui::ClearActiveID();
    ImGui::SetKeyboardFocusHere();
    storage.SetBool(selecting, true);
  }
  const bool select = storage.GetBool(selecting, false);
  if (select) {
    flags = static_cast<ImGuiInputTextFlags>(
        static_cast<uint32_t>(flags) |
        static_cast<uint32_t>(ImGuiInputTextFlags_AutoSelectAll));
  }
  if (multiline) {
    ImGui::InputTextMultiline("##text", &text, ImVec2(width, i_spec.height),
                              flags);
  } else {
    result.entered =
        ImGui::InputTextWithHint("##text", hint.c_str(), &text, flags);
  }
  result.activated = ImGui::IsItemActivated();
  result.left = ImGui::IsItemDeactivated();
  if (select && !i_spec.focus && ImGui::IsItemActive()) {
    storage.SetBool(selecting, false);
  }
  ImGui::PopStyleVar();
  ImGui::PopFont();

  const Rect field{ImGui::GetItemRectMin(), ImGui::GetItemRectMax()};
  if (!i_spec.error.empty()) {
    Draw::border(field, Draw::mark(i_look, MARK_COLOR_RED),
                 Draw::corner(i_look));
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(width, i_look.fonts.header.size));
    const FontRef small{i_look.fonts.text.font, i_look.fonts.header.size};
    Draw::text({at, ImVec2(at.x + width, at.y + small.size)},
               {i_spec.error, small, Draw::mark(i_look, MARK_COLOR_RED)});
  } else if (i_spec.wrong) {
    Draw::border(field, Draw::mark(i_look, MARK_COLOR_RED),
                 Draw::corner(i_look));
  } else if (ImGui::IsItemActive()) {
    Draw::border(field, Draw::color(i_look, COLOR_TOKEN_FOCUS),
                 Draw::corner(i_look));
  }
  ImGui::EndGroup();
  ImGui::PopID();

  if (text != i_spec.value) {
    result.changed = std::move(text);
  }
  return result;
}

}  // namespace iv::ui
