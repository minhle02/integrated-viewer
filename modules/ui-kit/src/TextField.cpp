#include "iv/ui/TextField.h"

#include <imgui.h>
#include <imgui_internal.h>  // ClearActiveID, GetInputTextState
#include <imgui_stdlib.h>

#include <algorithm>
#include <cstdint>

#include "Draw.h"

namespace iv::ui {
namespace {

// What the field takes over while it has the keyboard: it then keeps its own
// copy of the text, which only its callback changes.
struct Takeover {
  // None: the text stays.
  std::optional<std::string_view> text;
  int32_t cursor = 0;
  bool done = false;
};

int takeOver(ImGuiInputTextCallbackData* const o_data) {
  Takeover& takeover = *static_cast<Takeover*>(o_data->UserData);
  if (takeover.text) {
    o_data->DeleteChars(0, o_data->BufTextLen);
    o_data->InsertChars(0, takeover.text->data(),
                        takeover.text->data() + takeover.text->size());
  }
  o_data->CursorPos = std::clamp(takeover.cursor, 0, o_data->BufTextLen);
  o_data->SelectionStart = o_data->CursorPos;
  o_data->SelectionEnd = o_data->CursorPos;
  takeover.done = true;
  return 0;
}

}  // namespace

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
  // The same goes for the place of the cursor. It is kept as the place from 1,
  // and 0 is none.
  const ImGuiID placing = ImGui::GetID("##placing");
  Takeover takeover;
  if (i_spec.edit) {
    text = i_spec.edit->text;
    takeover.text = i_spec.edit->text;
    storage.SetInt(placing, static_cast<int32_t>(i_spec.edit->cursor) + 1);
    if (ImGui::GetActiveID() != ImGui::GetID("##text")) {
      ImGui::SetKeyboardFocusHere();
    }
  }
  const int32_t place = storage.GetInt(placing, 0);
  if (place > 0) {
    takeover.cursor = place - 1;
    flags = static_cast<ImGuiInputTextFlags>(
        static_cast<uint32_t>(flags) |
        static_cast<uint32_t>(ImGuiInputTextFlags_CallbackAlways));
  }
  // Dear ImGui keeps how far a long text is scrolled when the field gets
  // another width. It starts again from the cursor.
  const ImGuiID widthId = ImGui::GetID("##width");
  if (storage.GetFloat(widthId, width) != width) {
    if (ImGuiInputTextState* const state =
            ImGui::GetInputTextState(ImGui::GetID("##text"));
        state != nullptr) {
      state->Scroll.x = 0.0F;
      state->CursorFollow = true;
    }
  }
  storage.SetFloat(widthId, width);
  if (multiline) {
    ImGui::InputTextMultiline("##text", &text, ImVec2(width, i_spec.height),
                              flags);
  } else {
    result.entered =
        ImGui::InputTextWithHint("##text", hint.c_str(), &text, flags,
                                 place > 0 ? takeOver : nullptr, &takeover);
  }
  result.activated = ImGui::IsItemActivated();
  result.left = ImGui::IsItemDeactivated();
  result.active = ImGui::IsItemActive();
  if (takeover.done) {
    storage.SetInt(placing, 0);
  }
  if (const ImGuiInputTextState* const state =
          ImGui::GetInputTextState(ImGui::GetItemID());
      result.active && state != nullptr) {
    result.cursor = static_cast<size_t>(state->GetCursorPos());
  }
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
