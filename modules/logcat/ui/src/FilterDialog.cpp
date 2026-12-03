#include "iv/logcat/ui/FilterDialog.h"

#include <imgui.h>

#include <array>
#include <optional>
#include <string_view>

#include "iv/logcat/core/LogLine.h"
#include "iv/logcat/ui/Format.h"
#include "iv/ui/Button.h"
#include "iv/ui/Dialog.h"
#include "iv/ui/Icons.h"
#include "iv/ui/SegmentedControl.h"
#include "iv/ui/SwatchPicker.h"
#include "iv/ui/Text.h"
#include "iv/ui/TextField.h"
#include "iv/ui/ToggleButton.h"

namespace iv::logcat {
namespace {

constexpr float DIALOG_WIDTH = 480.0F;
constexpr float LABEL_WIDTH = 72.0F;
constexpr float ASPECT_WIDTH = 28.0F;
constexpr std::array<const char*, 4> FIELDS = {"PID", "TID", "Tag", "Message"};
constexpr std::array<std::optional<TextMatch> Predicate::*, 4> MEMBERS = {
    &Predicate::pid, &Predicate::tid, &Predicate::tag, &Predicate::message};

void label(const std::string_view i_text, const ui::Look& i_look) {
  ui::Text::draw({.text = i_text, .kind = ui::TEXT_KIND_DIM}, i_look);
  ImGui::SameLine(LABEL_WIDTH + ui::SPACING_16);
}

// Which color a filter gives, if it gives one at all.
void colorRow(const ui::Look& i_look, FilterItem& o_item) {
  label("Color", i_look);
  std::optional<ui::MarkColor> chosen;
  if (o_item.color) {
    chosen = static_cast<ui::MarkColor>(*o_item.color % ui::MARK_COLOR_MAX);
  }
  if (const auto picked =
          ui::SwatchPicker::draw({.id = "color", .chosen = chosen}, i_look)) {
    o_item.color = static_cast<uint8_t>(*picked);
  }
  if (o_item.filter.kind == FILTER_KIND_POSITIVE) {
    ImGui::SameLine(0.0F, ui::SPACING_12);
    if (ui::ToggleButton::draw(
            {.id = "none", .label = "None", .on = !o_item.color}, i_look)) {
      o_item.color.reset();
    }
  }
}

void levelRow(const ui::Look& i_look, Predicate& o_when) {
  label("Levels", i_look);
  for (uint8_t level = LOG_LEVEL_VERBOSE; level < LOG_LEVEL_MAX; ++level) {
    const bool on = (o_when.levels & (1U << level)) != 0U;
    ImGui::PushID(level);
    if (ui::ToggleButton::draw(
            {.id = "level", .label = Format::level(level), .on = on}, i_look)) {
      o_when.levels = static_cast<LevelMask>(o_when.levels ^ (1U << level));
    }
    ImGui::PopID();
    ImGui::SameLine(0.0F, ui::SPACING_2);
  }
  ImGui::SameLine(0.0F, ui::SPACING_8);
  ui::Text::draw({.text = "none chosen: any", .kind = ui::TEXT_KIND_DIM},
                 i_look);
}

// The four pattern fields. Whether Enter was pressed in one.
bool patternRows(const ui::Look& i_look, FilterDialogMemory& o_memory) {
  bool entered = false;
  for (size_t index = 0U; index < FIELDS.size(); ++index) {
    ImGui::PushID(static_cast<int>(index));
    label(FIELDS.at(index), i_look);
    const float width =
        ImGui::GetContentRegionAvail().x - ASPECT_WIDTH - ui::SPACING_4;
    const ui::TextFieldResult typed =
        ui::TextField::draw({.id = "pattern",
                             .value = o_memory.patterns.at(index),
                             .width = width,
                             .monospace = true},
                            i_look);
    if (typed.changed) {
      o_memory.patterns.at(index) = *typed.changed;
    }
    entered = entered || typed.entered;
    ImGui::SameLine(0.0F, ui::SPACING_4);
    if (ui::ToggleButton::draw({.id = "case",
                                .label = ui::ICON_CASE_SENSITIVE,
                                .on = o_memory.matchCase.at(index),
                                .tooltip = "Match case"},
                               i_look)) {
      o_memory.matchCase.at(index) = !o_memory.matchCase.at(index);
    }
    ImGui::PopID();
  }
  return entered;
}

// The filter as the dialog has it.
FilterItem itemOf(const FilterDialogMemory& i_memory) {
  FilterItem item = i_memory.item;
  for (size_t index = 0U; index < FIELDS.size(); ++index) {
    std::optional<TextMatch>& match = item.filter.when.*MEMBERS.at(index);
    match.reset();
    if (!i_memory.patterns.at(index).empty()) {
      match =
          TextMatch{i_memory.patterns.at(index), !i_memory.matchCase.at(index)};
    }
  }
  // A color filter is there to color.
  if (item.filter.kind == FILTER_KIND_COLOR && !item.color) {
    item.color = static_cast<uint8_t>(ui::MARK_COLOR_TEAL);
  }
  if (item.filter.kind == FILTER_KIND_NEGATIVE) {
    item.color.reset();
  }
  return item;
}

bool hasCondition(const Predicate& i_when) {
  return i_when.levels != 0U || i_when.pid || i_when.tid || i_when.tag ||
         i_when.message;
}

// Draws the content. Whether to apply, or nothing if the dialog stays.
std::optional<bool> content(const ui::Look& i_look,
                            FilterDialogMemory& o_memory) {
  label("Name", i_look);
  const ui::TextFieldResult name = ui::TextField::draw(
      {.id = "name", .value = o_memory.item.name, .hint = "Optional"}, i_look);
  if (name.changed) {
    o_memory.item.name = *name.changed;
  }

  label("Kind", i_look);
  constexpr std::array<std::string_view, FILTER_KIND_MAX> KINDS = {
      "Positive", "Negative", "Color"};
  if (const auto kind = ui::SegmentedControl::draw(
          {.id = "kind", .labels = KINDS, .chosen = o_memory.item.filter.kind},
          i_look)) {
    o_memory.item.filter.kind = static_cast<FilterKind>(*kind);
  }
  // The row stays when there is no color to choose, so that the dialog does
  // not move under the mouse.
  if (o_memory.item.filter.kind == FILTER_KIND_NEGATIVE) {
    label("Color", i_look);
    ui::Text::draw(
        {.text = "none: its lines are hidden", .kind = ui::TEXT_KIND_DIM},
        i_look);
  } else {
    colorRow(i_look, o_memory.item);
  }
  levelRow(i_look, o_memory.item.filter.when);
  const bool entered = patternRows(i_look, o_memory) || name.entered;

  const Predicate when = itemOf(o_memory).filter.when;
  // A filter that is on and has no condition would match every line.
  const bool blank = o_memory.item.filter.enabled && !hasCondition(when);
  std::optional<bool> done;
  if (ui::Button::draw({.id = "cancel", .label = "Cancel"}, i_look)) {
    done = false;
  }
  ImGui::SameLine(0.0F, ui::SPACING_8);
  const bool pressed = ui::Button::draw({.id = "apply",
                                         .label = "Apply",
                                         .kind = ui::BUTTON_KIND_PRIMARY,
                                         .disabled = blank},
                                        i_look);
  if (pressed || (entered && !blank)) {
    done = true;
  }
  return done;
}

}  // namespace

void FilterDialog::openNew(FilterDialogMemory& o_memory) {
  o_memory = FilterDialogMemory{};
  o_memory.open = true;
}

void FilterDialog::openEdit(FilterDialogMemory& o_memory,
                            const FilterItem& i_item) {
  openNew(o_memory);
  o_memory.isNew = false;
  o_memory.item = i_item;
  for (size_t index = 0U; index < FIELDS.size(); ++index) {
    if (const auto& match = i_item.filter.when.*MEMBERS.at(index)) {
      o_memory.patterns.at(index) = match->pattern;
      o_memory.matchCase.at(index) = !match->ignoreCase;
    }
  }
}

void FilterDialog::draw(const ui::Look& i_look, FilterDialogMemory& o_memory,
                        const mvu::Dispatch<FiltersMsg>& i_dispatch) {
  const ui::DialogResult dialog =
      ui::Dialog::begin({.id = "filter",
                         .title = o_memory.isNew ? "Add filter" : "Edit filter",
                         .open = o_memory.open,
                         .width = DIALOG_WIDTH},
                        i_look);
  if (!dialog.visible) {
    return;
  }
  std::optional<bool> done = content(i_look, o_memory);
  if (dialog.dismissed) {
    done = false;
  }
  ui::Dialog::end();
  if (!done) {
    return;
  }
  o_memory.open = false;
  if (*done) {
    if (o_memory.isNew) {
      i_dispatch.send(FilterAdded{itemOf(o_memory)});
    } else {
      i_dispatch.send(FilterChanged{itemOf(o_memory)});
    }
    i_dispatch.send(FiltersApplyPressed{});
  }
}

}  // namespace iv::logcat
