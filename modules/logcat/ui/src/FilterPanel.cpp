#include "iv/logcat/ui/FilterPanel.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>

#include "iv/logcat/app/filters/FilterChanges.h"
#include "iv/logcat/app/filters/FilterSets.h"
#include "iv/logcat/ui/Format.h"
#include "iv/ui/Button.h"
#include "iv/ui/Checkbox.h"
#include "iv/ui/ContextMenu.h"
#include "iv/ui/Dialog.h"
#include "iv/ui/GroupHeader.h"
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

constexpr float SET_INDENT = 16.0F;
constexpr float DELETE_WIDTH = 360.0F;

// The items of the menu of a set, in their order.
enum SetItem : uint8_t {
  SET_ITEM_RENAME = 0,
  SET_ITEM_UP,
  SET_ITEM_DOWN,
  SET_ITEM_EXPORT,
  SET_ITEM_DELETE,
  SET_ITEM_MAX,
};

// What the header asked for.
struct HeaderAsk {
  bool newSet = false;
  bool menu = false;
};

HeaderAsk header(const FiltersState& i_state, const ui::Look& i_look,
                 const bool i_canTransfer,
                 const mvu::Dispatch<FiltersMsg>& i_dispatch) {
  HeaderAsk ask;
  const bool all = std::ranges::all_of(i_state.sets, &NamedFilters::on);
  ui::SidePanel::header("Filters", i_look, [&] {
    if (ui::Checkbox::draw({.id = "all", .label = "all", .checked = all},
                           i_look)) {
      i_dispatch.send(SetsAllToggled{!all});
    }
    ImGui::SameLine(0.0F, ui::SPACING_12);
    ask.newSet = ui::Button::draw({.id = "new-set",
                                   .label = "New set",
                                   .tooltip = "Add an empty filter set"},
                                  i_look);
    ImGui::SameLine(0.0F, ui::SPACING_8);
    if (ui::Button::draw(
            {.id = "apply",
             .label = "Apply",
             .kind = ui::BUTTON_KIND_PRIMARY,
             .disabled = !FilterChanges::listNeedsReading(i_state)},
            i_look)) {
      i_dispatch.send(FiltersApplyPressed{});
    }
    if (i_canTransfer) {
      ImGui::SameLine(0.0F, ui::SPACING_8);
      ask.menu = ui::Button::draw({.id = "transfer",
                                   .icon = ui::ICON_ELLIPSIS,
                                   .tooltip = "Import and export"},
                                  i_look);
    }
  });
  return ask;
}

// The menu of the Filters tab: Import and Export.
std::optional<FilterTransfer> panelMenu(const bool i_open,
                                        const ui::Look& i_look) {
  constexpr std::array<ui::MenuItem, 2> ITEMS = {
      {{.label = "Import\xE2\x80\xA6"}, {.label = "Export\xE2\x80\xA6"}}};
  const ui::ContextMenuResult result = ui::ContextMenu::draw(
      {.id = "panel-menu", .open = i_open, .items = ITEMS}, i_look);
  if (!result.chosen) {
    return std::nullopt;
  }
  return FilterTransfer{.kind = *result.chosen == 0U ? TRANSFER_KIND_IMPORT
                                                     : TRANSFER_KIND_EXPORT,
                        .set = std::nullopt};
}

void startRename(const NamedFilters& i_set, FilterPanelMemory& o_memory) {
  o_memory.renaming = i_set.id;
  o_memory.name = i_set.name;
  o_memory.focusName = true;
}

std::optional<FilterTransfer> setMenu(
    const FiltersState& i_state, const bool i_open, const bool i_canTransfer,
    const ui::Look& i_look, FilterPanelMemory& o_memory,
    const mvu::Dispatch<FiltersMsg>& i_dispatch) {
  const NamedFilters* const set =
      FilterSets::find(i_state.sets, o_memory.menuSet);
  if (set == nullptr) {
    return std::nullopt;
  }
  const std::array<ui::MenuItem, SET_ITEM_MAX> items = {{
      {.label = "Rename"},
      {.label = "Move up", .disabled = set == &i_state.sets.front()},
      {.label = "Move down", .disabled = set == &i_state.sets.back()},
      {.label = "Export\xE2\x80\xA6", .disabled = !i_canTransfer},
      {.label = "Delete",
       .disabled = i_state.sets.size() == 1U,
       .separated = true},
  }};
  const ui::ContextMenuResult result = ui::ContextMenu::draw(
      {.id = "set-menu", .open = i_open, .items = items}, i_look);
  if (!result.chosen) {
    return std::nullopt;
  }
  switch (static_cast<SetItem>(*result.chosen)) {
    case SET_ITEM_RENAME:
      startRename(*set, o_memory);
      break;
    case SET_ITEM_UP:
      i_dispatch.send(SetMoved{set->id, FILTER_STEP_UP});
      break;
    case SET_ITEM_DOWN:
      i_dispatch.send(SetMoved{set->id, FILTER_STEP_DOWN});
      break;
    case SET_ITEM_EXPORT:
      return FilterTransfer{.kind = TRANSFER_KIND_EXPORT, .set = set->id};
    default:
      // A set with no filter goes at once.
      if (set->items.empty()) {
        i_dispatch.send(SetRemoved{set->id});
      } else {
        o_memory.deleting = set->id;
      }
      break;
  }
  return std::nullopt;
}

void deleteDialog(const FiltersState& i_state, const ui::Look& i_look,
                  FilterPanelMemory& o_memory,
                  const mvu::Dispatch<FiltersMsg>& i_dispatch) {
  const NamedFilters* const set =
      o_memory.deleting ? FilterSets::find(i_state.sets, *o_memory.deleting)
                        : nullptr;
  const ui::DialogResult dialog =
      ui::Dialog::begin({.id = "delete-set",
                         .title = "Delete filter set",
                         .open = set != nullptr,
                         .width = DELETE_WIDTH},
                        i_look);
  if (!dialog.visible) {
    return;
  }
  const std::string text = std::format("Delete {} and its {} filters?",
                                       set->name, set->items.size());
  ui::Text::draw({.text = text, .wrap = true}, i_look);
  const bool cancelled =
      ui::Button::draw({.id = "cancel", .label = "Cancel"}, i_look) ||
      dialog.dismissed;
  ImGui::SameLine(0.0F, ui::SPACING_8);
  const bool confirmed =
      ui::Button::draw(
          {.id = "delete", .label = "Delete", .kind = ui::BUTTON_KIND_PRIMARY},
          i_look) ||
      dialog.accepted;
  ui::Dialog::end();
  if (confirmed) {
    i_dispatch.send(SetRemoved{set->id});
  }
  if (confirmed || cancelled) {
    o_memory.deleting.reset();
  }
}

// Says what is wrong with a filter, or the quick filter if it names none.
void problem(const FiltersState& i_state, const std::string_view i_what,
             const RequestError& i_error, const ui::Look& i_look) {
  std::string which = "Quick filter";
  for (const FilterItem& item : i_state.active) {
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

void filterRow(const FilterItem& i_item, const NamedFilters& i_set,
               const ui::Look& i_look, FilterPanelMemory& o_memory,
               FilterDialogMemory& o_dialog,
               const mvu::Dispatch<FiltersMsg>& i_dispatch) {
  const FilterId id = i_item.filter.id;
  const std::string name = std::format("filter{}", id);
  const std::string label = labelOf(i_item);
  const bool selected = o_memory.selected == id;
  std::optional<ui::UserLook> look;
  if (i_item.color) {
    look = ui::UserLook{*i_item.color, i_item.style};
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
                         .look = look,
                         .selected = selected,
                         .dim = !i_set.on,
                         .indent = SET_INDENT,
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
    FilterDialog::openEdit(o_dialog, i_item, i_set.id);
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

// One set: its header, and its filters while it is open.
void drawSet(const FiltersState& i_state, const NamedFilters& i_set,
             const ui::Look& i_look, FilterPanelMemory& o_memory,
             FilterDialogMemory& o_dialog, bool& o_menuAsked,
             const mvu::Dispatch<FiltersMsg>& i_dispatch) {
  const bool open =
      std::ranges::find(i_state.closed, i_set.id) == i_state.closed.end();
  const bool renaming = o_memory.renaming == i_set.id;
  const std::string id = std::format("set{}", i_set.id);
  const std::string count = std::to_string(i_set.items.size());
  const ui::GroupHeaderResult result =
      ui::GroupHeader::draw({.id = id.c_str(),
                             .label = i_set.name,
                             .open = open,
                             .on = i_set.on,
                             .note = count,
                             .renaming = renaming,
                             .renameValue = o_memory.name,
                             .renameFocus = renaming && o_memory.focusName},
                            i_look);
  if (renaming) {
    o_memory.focusName = false;
  }
  if (result.renamed) {
    o_memory.name = *result.renamed;
  }
  if (result.renameDone) {
    i_dispatch.send(SetRenamed{i_set.id, o_memory.name});
    o_memory.renaming.reset();
  }
  if (result.openToggled) {
    i_dispatch.send(SetOpened{i_set.id, !open});
  }
  if (result.switched) {
    i_dispatch.send(SetToggled{i_set.id, !i_set.on});
  }
  if (result.added) {
    FilterDialog::openNew(o_dialog, i_set.id);
    if (!open) {
      i_dispatch.send(SetOpened{i_set.id, true});
    }
  }
  if (result.menuAsked) {
    o_memory.menuSet = i_set.id;
    o_menuAsked = true;
  }
  if (!open) {
    return;
  }
  for (const FilterItem& item : i_set.items) {
    filterRow(item, i_set, i_look, o_memory, o_dialog, i_dispatch);
  }
  if (i_set.items.empty()) {
    ui::Text::draw({.text = "No filters. Press + to add one.",
                    .kind = ui::TEXT_KIND_DIM,
                    .wrap = true,
                    .margin = ui::SPACING_8},
                   i_look);
  }
}

}  // namespace

std::optional<FilterTransfer> FilterPanel::draw(
    const FiltersState& i_state, const ui::Look& i_look,
    const bool i_canTransfer, FilterPanelMemory& o_memory,
    FilterDialogMemory& o_dialog, const mvu::Dispatch<FiltersMsg>& i_dispatch) {
  const HeaderAsk ask = header(i_state, i_look, i_canTransfer, i_dispatch);
  if (ask.newSet) {
    o_memory.setsBeforeNew = i_state.sets.size();
    i_dispatch.send(SetAdded{});
  } else if (o_memory.setsBeforeNew &&
             i_state.sets.size() > *o_memory.setsBeforeNew) {
    startRename(i_state.sets.back(), o_memory);
    o_memory.setsBeforeNew.reset();
  }
  std::optional<FilterTransfer> transfer = panelMenu(ask.menu, i_look);
  refusal(i_state, i_look);
  bool menuAsked = false;
  for (const NamedFilters& set : i_state.sets) {
    drawSet(i_state, set, i_look, o_memory, o_dialog, menuAsked, i_dispatch);
  }
  if (const auto asked = setMenu(i_state, menuAsked, i_canTransfer, i_look,
                                 o_memory, i_dispatch)) {
    transfer = asked;
  }
  deleteDialog(i_state, i_look, o_memory, i_dispatch);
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
  }
  return transfer;
}

}  // namespace iv::logcat
