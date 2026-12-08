#include "iv/logcat/ui/FilterPanel.h"

#include <imgui.h>

#include <algorithm>
#include <format>
#include <string>
#include <string_view>

#include "iv/logcat/app/filters/FilterChanges.h"
#include "iv/logcat/ui/Format.h"
#include "iv/ui/Button.h"
#include "iv/ui/Checkbox.h"
#include "iv/ui/Icons.h"
#include "iv/ui/ListRow.h"
#include "iv/ui/SidePanel.h"
#include "iv/ui/Text.h"

namespace iv::logcat {
namespace {

std::string labelOf(const FilterItem& i_item) {
  if (!i_item.name.empty()) {
    return i_item.name;
  }
  const std::string conditions = Format::conditions(i_item.filter.when);
  return conditions.empty() ? "(no condition)" : conditions;
}

void header(const FiltersState& i_state, const ui::Look& i_look,
            FilterDialogMemory& o_dialog,
            const mvu::Dispatch<FiltersMsg>& i_dispatch) {
  const bool all =
      !i_state.items.empty() &&
      std::ranges::all_of(i_state.items, [](const FilterItem& i_item) {
        return i_item.filter.enabled;
      });
  ui::SidePanel::header("Filters", i_look, [&] {
    if (ui::Checkbox::draw({.id = "all", .label = "all", .checked = all},
                           i_look)) {
      i_dispatch.send(FiltersAllToggled{!all});
    }
    ImGui::SameLine(0.0F, ui::SPACING_12);
    if (ui::Button::draw(
            {.id = "add", .icon = ui::ICON_PLUS, .tooltip = "Add a filter"},
            i_look)) {
      FilterDialog::openNew(o_dialog);
    }
    ImGui::SameLine(0.0F, ui::SPACING_8);
    if (ui::Button::draw(
            {.id = "apply",
             .label = "Apply",
             .kind = ui::BUTTON_KIND_PRIMARY,
             .disabled = !FilterChanges::listNeedsReading(i_state)},
            i_look)) {
      i_dispatch.send(FiltersApplyPressed{});
    }
  });
}

// Says what is wrong with a filter, or the quick filter if it names none.
void problem(const FiltersState& i_state, const std::string_view i_what,
             const RequestError& i_error, const ui::Look& i_look) {
  std::string which = "Quick filter";
  for (const FilterItem& item : i_state.items) {
    if (i_error.filterId == item.filter.id) {
      which = labelOf(item);
    }
  }
  const std::string text =
      std::format("{} {}: {}", i_what, which, i_error.error.message);
  ui::Text::draw({.text = text,
                  .kind = ui::TEXT_KIND_ERROR,
                  .wrap = true,
                  .margin = ui::SPACING_8},
                 i_look);
}

// Why the engine refused the last set, and which color filter is not used.
void refusal(const FiltersState& i_state, const ui::Look& i_look) {
  if (const auto* const rejected =
          std::get_if<FiltersRejected>(&i_state.phase)) {
    problem(i_state, "Not applied.", rejected->error, i_look);
  }
  if (i_state.colorError) {
    problem(i_state, "Not used.", *i_state.colorError, i_look);
  }
}

void filterRow(const FilterItem& i_item, const ui::Look& i_look,
               FilterPanelMemory& o_memory, FilterDialogMemory& o_dialog,
               const mvu::Dispatch<FiltersMsg>& i_dispatch) {
  const FilterId id = i_item.filter.id;
  const std::string name = std::format("filter{}", id);
  const std::string label = labelOf(i_item);
  const bool selected = o_memory.selected == id;
  std::optional<ui::MarkColor> mark;
  if (i_item.color) {
    mark = static_cast<ui::MarkColor>(*i_item.color % ui::MARK_COLOR_MAX);
  }
  const char* sign = "";
  if (i_item.filter.kind == FILTER_KIND_POSITIVE) {
    sign = "+";
  } else if (i_item.filter.kind == FILTER_KIND_NEGATIVE) {
    sign = "-";
  }
  const ui::ListRowResult result =
      ui::ListRow::draw({.id = name.c_str(),
                         .label = label,
                         .checked = i_item.filter.enabled,
                         .sign = sign,
                         .mark = mark,
                         .selected = selected,
                         .removable = selected,
                         .editable = selected,
                         .movable = selected},
                        i_look);
  if (result.toggled) {
    i_dispatch.send(FilterToggled{id, !i_item.filter.enabled});
  }
  if (result.clicked) {
    o_memory.selected = id;
  }
  if (result.opened || result.edited) {
    FilterDialog::openEdit(o_dialog, i_item);
  }
  if (result.removed) {
    i_dispatch.send(FilterRemoved{id});
  }
  if (result.movedUp) {
    i_dispatch.send(FilterMoved{id, FILTER_STEP_UP});
  }
  if (result.movedDown) {
    i_dispatch.send(FilterMoved{id, FILTER_STEP_DOWN});
  }
}

}  // namespace

void FilterPanel::draw(const FiltersState& i_state, const ui::Look& i_look,
                       FilterPanelMemory& o_memory,
                       FilterDialogMemory& o_dialog,
                       const mvu::Dispatch<FiltersMsg>& i_dispatch) {
  header(i_state, i_look, o_dialog, i_dispatch);
  refusal(i_state, i_look);
  for (const FilterItem& item : i_state.items) {
    filterRow(item, i_look, o_memory, o_dialog, i_dispatch);
  }
  // The quick filter has no name, no checkbox and no sign: it narrows.
  if (FilterChanges::isSet(i_state.quick)) {
    const std::string conditions = Format::conditions(i_state.quick);
    if (ui::ListRow::draw({.id = "quick",
                           .label = conditions,
                           .mark = ui::MARK_COLOR_YELLOW,
                           .note = "quick",
                           .removable = true},
                          i_look)
            .removed) {
      i_dispatch.send(QuickCleared{});
    }
  } else if (i_state.items.empty()) {
    ui::Text::draw({.text = "No filters. Press + to add one.",
                    .kind = ui::TEXT_KIND_DIM,
                    .wrap = true,
                    .margin = ui::SPACING_8},
                   i_look);
  }
}

}  // namespace iv::logcat
