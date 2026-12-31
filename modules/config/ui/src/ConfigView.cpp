#include "iv/config/ui/ConfigView.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "iv/config/app/CatalogLookup.h"
#include "iv/config/app/ImportVerdicts.h"
#include "iv/mvu/Overloaded.h"
#include "iv/ui/Button.h"
#include "iv/ui/Checkbox.h"
#include "iv/ui/Dialog.h"
#include "iv/ui/Switch.h"
#include "iv/ui/TabBar.h"
#include "iv/ui/Text.h"
#include "iv/ui/TextField.h"
#include "iv/ui/Theme.h"
#include "iv/ui/Tokens.h"

namespace iv::config {
namespace {

using Send = mvu::Dispatch<ConfigMsg>;

constexpr const char* DIALOG_ID = "config-dialog";
constexpr float EXPORT_WIDTH = 460.0F;
constexpr float IMPORT_WIDTH = 620.0F;
constexpr float STAGED_WIDTH = 780.0F;
constexpr float BUTTON_WIDTH = 104.0F;
constexpr float TEXT_HEIGHT = 240.0F;
constexpr float LIST_HEIGHT = 440.0F;
// What the title, the buttons and the margins of a dialog take.
constexpr float DIALOG_EDGE = 180.0F;
constexpr float NAME_WIDTH = 320.0F;
constexpr float ROW_NAME_WIDTH = 200.0F;
constexpr float ROW_INDENT = 24.0F;
constexpr float MARK_WIDTH = 16.0F;

constexpr std::array<std::string_view, IMPORT_TAB_MAX> TAB_LABELS = {
    "From file", "From text"};

std::string_view refusalOf(const NameVerdict i_verdict) {
  switch (i_verdict) {
    case NAME_VERDICT_EMPTY:
      return "Give it a name.";
    case NAME_VERDICT_IN_USE:
      return "Refused: this name is in use. Change the name to import it.";
    case NAME_VERDICT_NO_ROOM:
      return "Refused: it does not fit.";
    case NAME_VERDICT_OK:
    case NAME_VERDICT_MAX:
      break;
  }
  return {};
}

ui::DialogResult beginDialog(const std::string_view i_title,
                             const float i_width, const ui::Look& i_look) {
  return ui::Dialog::begin(
      {.id = DIALOG_ID, .title = i_title, .open = true, .width = i_width},
      i_look);
}

void note(const std::string_view i_text, const ui::Look& i_look) {
  ui::Text::draw({.text = i_text, .kind = ui::TEXT_KIND_DIM, .wrap = true},
                 i_look);
}

bool button(const char* const i_id, const std::string_view i_label,
            const ui::Look& i_look, const bool i_disabled = false,
            const ui::ButtonKind i_kind = ui::BUTTON_KIND_NORMAL) {
  return ui::Button::draw({.id = i_id,
                           .label = i_label,
                           .kind = i_kind,
                           .disabled = i_disabled,
                           .width = BUTTON_WIDTH},
                          i_look);
}

// Places the cursor so that i_count buttons end at the right edge.
void toRight(const uint32_t i_count) {
  const float width = static_cast<float>(i_count) * BUTTON_WIDTH +
                      static_cast<float>(i_count - 1U) * ui::SPACING_8;
  ImGui::SetCursorPosX(std::max(
      ImGui::GetCursorPosX(),
      ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - width));
}

// A list that is as high as its content, up to what the window holds.
void beginList(const char* const i_id) {
  const float most = std::clamp(ImGui::GetMainViewport()->Size.y - DIALOG_EDGE,
                                120.0F, LIST_HEIGHT);
  ImGui::SetNextWindowSizeConstraints(ImVec2(0.0F, 0.0F),
                                      ImVec2(FLT_MAX, most));
  ImGui::BeginChild(i_id, ImVec2(0.0F, 0.0F), ImGuiChildFlags_AutoResizeY);
}

std::string_view titleOf(const Exporting& i_window, std::string& o_hold) {
  if (!i_window.list) {
    return "Export configuration";
  }
  const auto found = std::ranges::find(i_window.snapshot.lists, *i_window.list,
                                       &ListSnapshot::id);
  if (found == i_window.snapshot.lists.end()) {
    return "Export";
  }
  o_hold = std::format("Export {}", found->title);
  return o_hold;
}

// One check box of the export window, with a note after it.
struct Choice {
  size_t index = 0U;
  std::string_view name;
  std::string_view note;
};

void choice(const Choice& i_choice, const Exporting& i_window,
            const ui::Look& i_look, const Send& i_send) {
  const size_t index = i_choice.index;
  ImGui::PushID(static_cast<int>(index));
  const bool checked = index < i_window.take.size() && i_window.take[index];
  if (ui::Checkbox::draw(
          {.id = "take", .label = i_choice.name, .checked = checked}, i_look)) {
    i_send.send(ChoiceToggled{index});
  }
  ImGui::SameLine(0.0F, ui::SPACING_12);
  ui::Text::draw({.text = i_choice.note, .kind = ui::TEXT_KIND_DIM}, i_look);
  ImGui::PopID();
}

void exporting(const Exporting& i_window, const ui::Look& i_look,
               const Send& i_send) {
  std::string hold;
  const auto dialog =
      beginDialog(titleOf(i_window, hold), EXPORT_WIDTH, i_look);
  if (!dialog.visible) {
    return;
  }
  if (!i_window.list) {
    note(
        "The file holds your choices. It does not hold bookmarks, recent "
        "values, open panels, secrets or plugins.",
        i_look);
  }
  beginList("choices");
  if (i_window.list) {
    for (const ListSnapshot& list : i_window.snapshot.lists) {
      if (list.id != *i_window.list) {
        continue;
      }
      for (size_t at = 0U; at < list.items.size(); ++at) {
        const size_t rows = list.items[at].rows.size();
        choice({.index = at,
                .name = CatalogLookup::nameOf(list.items[at]),
                .note = std::format("{} {}", rows, list.rowsKey)},
               i_window, i_look, i_send);
      }
    }
  } else {
    size_t index = 0U;
    for (const ListSnapshot& list : i_window.snapshot.lists) {
      choice({.index = index++, .name = list.title, .note = list.note},
             i_window, i_look, i_send);
    }
    for (const SettingsSnapshot& part : i_window.snapshot.settings) {
      choice({.index = index++, .name = part.title, .note = part.note},
             i_window, i_look, i_send);
    }
  }
  ImGui::EndChild();
  const bool none = !std::ranges::contains(i_window.take, true);
  toRight(3U);
  if (button("cancel", "Cancel", i_look) || dialog.dismissed) {
    i_send.send(CloseRequested{});
  }
  ImGui::SameLine(0.0F, ui::SPACING_8);
  if (button("copy", "Copy text", i_look, none)) {
    i_send.send(CopyPressed{});
  }
  ImGui::SameLine(0.0F, ui::SPACING_8);
  if (button("save", "Export…", i_look, none, ui::BUTTON_KIND_PRIMARY) ||
      (dialog.accepted && !none)) {
    i_send.send(SavePressed{});
  }
  ui::Dialog::end();
}

void copied(const Copied& i_window, const ui::Look& i_look,
            const Send& i_send) {
  const auto dialog = beginDialog("Copied", IMPORT_WIDTH, i_look);
  if (!dialog.visible) {
    return;
  }
  note(
      "The text is on the clipboard. Paste it in From text, or send it to "
      "another person.",
      i_look);
  // What is typed here changes nothing.
  ui::TextField::draw({.id = "copied",
                       .value = i_window.text,
                       .monospace = true,
                       .height = TEXT_HEIGHT},
                      i_look);
  toRight(1U);
  if (button("ok", "OK", i_look, false, ui::BUTTON_KIND_PRIMARY) ||
      dialog.dismissed || dialog.accepted) {
    i_send.send(CloseRequested{});
  }
  ui::Dialog::end();
}

void importing(const Importing& i_window, const ui::Look& i_look,
               const Send& i_send) {
  const auto dialog = beginDialog("Import", IMPORT_WIDTH, i_look);
  if (!dialog.visible) {
    return;
  }
  if (const auto tab = ui::TabBar::draw(
          {.id = "tabs", .labels = TAB_LABELS, .chosen = i_window.tab},
          i_look)) {
    i_send.send(TabPicked{static_cast<ImportTab>(*tab)});
  }
  if (i_window.tab == IMPORT_TAB_FILE) {
    note("Choose a configuration file.", i_look);
    if (button("choose", "Choose file…", i_look)) {
      i_send.send(ChooseFilePressed{});
    }
  } else {
    const auto text = ui::TextField::draw({.id = "text",
                                           .value = i_window.text,
                                           .monospace = true,
                                           .height = TEXT_HEIGHT},
                                          i_look);
    if (text.changed) {
      i_send.send(TextEdited{*text.changed});
    }
    note("Paste the text of a configuration file.", i_look);
  }
  if (!i_window.error.empty()) {
    ui::Text::draw(
        {.text = i_window.error, .kind = ui::TEXT_KIND_ERROR, .wrap = true},
        i_look);
  }
  const bool pasted = i_window.tab == IMPORT_TAB_TEXT;
  toRight(pasted ? 2U : 1U);
  if (button("cancel", "Cancel", i_look) || dialog.dismissed) {
    i_send.send(CloseRequested{});
  }
  if (pasted) {
    ImGui::SameLine(0.0F, ui::SPACING_8);
    if (button("next", "Next", i_look, i_window.text.empty(),
               ui::BUTTON_KIND_PRIMARY)) {
      i_send.send(NextPressed{});
    }
  }
  ui::Dialog::end();
}

std::string textOf(const kvstorage::Record& i_record,
                   const std::string_view i_key) {
  const kvstorage::Scalar* const scalar = i_record.find(i_key);
  const auto* const text =
      scalar == nullptr ? nullptr : std::get_if<std::string>(scalar);
  return text == nullptr ? std::string() : *text;
}

void stagedRow(const StagedList& i_list, const size_t i_listAt,
               const size_t i_itemAt, const size_t i_row,
               const ui::Look& i_look, const Send& i_send) {
  const StagedItem& item = i_list.items[i_itemAt];
  ImGui::PushID(static_cast<int>(i_row));
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ROW_INDENT);
  const float left = ImGui::GetCursorPosX();
  const RowText& shown = item.rows[i_row];
  ui::Text::draw(
      {.text = shown.mark, .kind = ui::TEXT_KIND_DIM, .width = MARK_WIDTH},
      i_look);
  ImGui::SameLine(left + MARK_WIDTH + ui::SPACING_8);
  const std::string name = textOf(item.item.rows[i_row], i_list.labelKey);
  if (i_list.rowsRenamed) {
    const auto typed = ui::TextField::draw(
        {.id = "row", .value = name, .width = ROW_NAME_WIDTH}, i_look);
    if (typed.changed) {
      i_send.send(NameEdited{i_listAt, i_itemAt, i_row, *typed.changed});
    }
  } else {
    ui::Text::draw({.text = name, .width = ROW_NAME_WIDTH}, i_look);
  }
  ImGui::SameLine(left + MARK_WIDTH + ROW_NAME_WIDTH + ui::SPACING_16 * 2.0F);
  // A command runs on the device, so all of it is shown.
  ui::Text::draw({.text = shown.detail,
                  .kind = ui::TEXT_KIND_DIM,
                  .monospace = true,
                  .wrap = true},
                 i_look);
  ImGui::PopID();
}

void stagedItem(const StagedList& i_list, const size_t i_listAt,
                const size_t i_itemAt, const NameVerdict i_verdict,
                const ui::Look& i_look, const Send& i_send) {
  const StagedItem& item = i_list.items[i_itemAt];
  ImGui::PushID(static_cast<int>(i_itemAt));
  if (ui::Checkbox::draw({.id = "take", .checked = item.take}, i_look)) {
    i_send.send(TakeToggled{i_listAt, i_itemAt});
  }
  ImGui::SameLine(0.0F, ui::SPACING_8);
  const std::string name = CatalogLookup::nameOf(item.item);
  const auto typed = ui::TextField::draw({.id = "name",
                                          .value = name,
                                          .error = refusalOf(i_verdict),
                                          .width = NAME_WIDTH},
                                         i_look);
  if (typed.changed) {
    i_send.send(NameEdited{i_listAt, i_itemAt, std::nullopt, *typed.changed});
  }
  if (!i_list.switchKey.empty()) {
    const kvstorage::Scalar* const scalar =
        item.item.fields.find(i_list.switchKey);
    const bool* const on =
        scalar == nullptr ? nullptr : std::get_if<bool>(scalar);
    ImGui::SameLine(0.0F, ui::SPACING_16);
    if (ui::Switch::draw(
            {.id = "switch", .label = "On", .on = on != nullptr && *on},
            i_look)) {
      i_send.send(SwitchToggled{i_listAt, i_itemAt});
    }
  }
  for (size_t row = 0U; row < item.rows.size(); ++row) {
    stagedRow(i_list, i_listAt, i_itemAt, row, i_look, i_send);
  }
  ImGui::Dummy(ImVec2(0.0F, ui::SPACING_4));
  ImGui::PopID();
}

void heading(const std::string_view i_text, const ui::Look& i_look) {
  ui::Text::draw({.text = i_text, .kind = ui::TEXT_KIND_HEADER}, i_look);
}

// The settings of the other parts. They wait for the next start.
void stagedSettings(const StagedContent& i_content, const ui::Look& i_look,
                    const Send& i_send) {
  if (i_content.settings.empty()) {
    return;
  }
  heading("Other settings", i_look);
  for (size_t at = 0U; at < i_content.settings.size(); ++at) {
    const StagedSettings& part = i_content.settings[at];
    ImGui::PushID(static_cast<int>(at));
    if (ui::Checkbox::draw(
            {.id = "take", .label = part.title, .checked = part.take},
            i_look)) {
      i_send.send(TakeToggled{std::nullopt, at});
    }
    ImGui::SameLine(0.0F, ui::SPACING_12);
    ui::Text::draw({.text = "At next start", .kind = ui::TEXT_KIND_DIM},
                   i_look);
    ImGui::Indent(ROW_INDENT);
    note(part.summary, i_look);
    ImGui::Unindent(ROW_INDENT);
    ImGui::PopID();
  }
}

void staged(const Staged& i_window, const ui::Look& i_look,
            const Send& i_send) {
  const std::string title =
      std::format("Check before you apply: {}", i_window.source);
  const auto dialog = beginDialog(title, STAGED_WIDTH, i_look);
  if (!dialog.visible) {
    return;
  }
  uint32_t refused = 0U;
  beginList("staged");
  for (size_t listAt = 0U; listAt < i_window.content.lists.size(); ++listAt) {
    const StagedList& list = i_window.content.lists[listAt];
    ImGui::PushID(static_cast<int>(listAt));
    heading(list.title, i_look);
    const std::vector<NameVerdict> verdicts = ImportVerdicts::of(list);
    for (size_t at = 0U; at < list.items.size(); ++at) {
      refused += verdicts[at] == NAME_VERDICT_OK ? 0U : 1U;
      stagedItem(list, listAt, at, verdicts[at], i_look, i_send);
    }
    ImGui::PopID();
  }
  ImGui::PushID("settings");
  stagedSettings(i_window.content, i_look, i_send);
  ImGui::PopID();
  for (const std::string& skipped : i_window.content.skipped) {
    note(std::format("Skipped {}.", skipped), i_look);
  }
  ImGui::EndChild();
  if (refused > 0U) {
    ui::Text::draw({.text = std::format("{} refused: not imported.", refused),
                    .kind = ui::TEXT_KIND_ERROR},
                   i_look);
  }
  toRight(3U);
  if (button("back", "Back", i_look)) {
    i_send.send(BackPressed{});
  }
  ImGui::SameLine(0.0F, ui::SPACING_8);
  if (button("cancel", "Cancel", i_look) || dialog.dismissed) {
    i_send.send(CloseRequested{});
  }
  ImGui::SameLine(0.0F, ui::SPACING_8);
  const bool nothing = !ImportVerdicts::addsSomething(i_window.content);
  if (button("apply", "Apply", i_look, nothing, ui::BUTTON_KIND_PRIMARY)) {
    i_send.send(ApplyPressed{});
  }
  ui::Dialog::end();
}

}  // namespace

void ConfigView::draw(const ConfigState& i_state, const ui::Look& i_look,
                      const Send& i_dispatch) {
  std::visit(
      mvu::Overloaded{
          [](const Closed&) {},
          [&](const Exporting& i_window) {
            exporting(i_window, i_look, i_dispatch);
          },
          [&](const Copied& i_window) { copied(i_window, i_look, i_dispatch); },
          [&](const Importing& i_window) {
            importing(i_window, i_look, i_dispatch);
          },
          [&](const Staged& i_window) { staged(i_window, i_look, i_dispatch); },
      },
      i_state.window);
}

void ConfigView::banner(const ConfigState& i_state, const bool i_canReload,
                        const ui::Look& i_look, const Send& i_dispatch) {
  if (!i_state.restartNeeded) {
    return;
  }
  const float height = ui::CONTROL_HEIGHT + 2.0F * ui::SPACING_4;
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  ImGui::GetWindowDrawList()->AddRectFilled(
      at, ImVec2(at.x + width, at.y + height),
      ui::Theme::packed(
          ui::Theme::color(i_look.theme, ui::COLOR_TOKEN_SELECTED)));
  ImGui::SetCursorScreenPos(
      ImVec2(at.x + ui::SPACING_12, at.y + ui::SPACING_4));
  ui::Text::draw({.text = "Restart the app to use the new settings."}, i_look);
  if (i_canReload) {
    ImGui::SameLine(0.0F, ui::SPACING_12);
    if (button("reload", "Reload", i_look, false, ui::BUTTON_KIND_PRIMARY)) {
      i_dispatch.send(ReloadPressed{});
    }
  }
  ImGui::SetCursorScreenPos(ImVec2(at.x, at.y + height));
  ImGui::Dummy(ImVec2(width, 0.0F));
}

}  // namespace iv::config
