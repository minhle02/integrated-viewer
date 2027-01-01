#include "iv/logcat/ui/RowTable.h"

#include <array>
#include <utility>

#include "iv/logcat/app/rows/RowList.h"
#include "iv/logcat/ui/RowMenu.h"
#include "iv/logcat/ui/RowSource.h"

namespace iv::logcat {
namespace {

// By LogColumn. A width of 0 takes what the others leave.
constexpr std::array<ui::TableColumn, LOG_COLUMN_MAX> COLUMNS = {{
    {"Time", 132.0F, ui::TEXT_ALIGN_LEFT, true, false},
    {"Line", 72.0F, ui::TEXT_ALIGN_RIGHT, true, false},
    {"PID", 40.0F, ui::TEXT_ALIGN_RIGHT, true, false},
    {"TID", 40.0F, ui::TEXT_ALIGN_RIGHT, true, false},
    {"L", 12.0F, ui::TEXT_ALIGN_LEFT, false, true},
    {"Tag", 132.0F, ui::TEXT_ALIGN_LEFT, false, false},
    {"Message", 0.0F, ui::TEXT_ALIGN_LEFT, false, false, true},
}};

}  // namespace

RowTableResult RowTable::draw(const RowTableSpec& i_spec,
                              const RowListState& i_list,
                              const std::vector<FilterItem>& i_filters,
                              const ui::Look& i_look,
                              RowTableMemory& o_memory) {
  if (o_memory.widths.size() != i_spec.columns.size()) {
    o_memory.widths.clear();
    for (const LogColumn column : i_spec.columns) {
      o_memory.widths.push_back(COLUMNS.at(column).width);
    }
  }
  std::vector<ui::TableColumn> columns;
  columns.reserve(i_spec.columns.size());
  for (size_t index = 0U; index < i_spec.columns.size(); ++index) {
    ui::TableColumn column = COLUMNS.at(i_spec.columns[index]);
    column.width = o_memory.widths[index];
    columns.push_back(column);
  }

  o_memory.highlighter.use(i_spec.highlight);
  const RowSource source(i_list, i_spec.columns, i_filters,
                         o_memory.highlighter, i_spec.painter, i_spec.panel);
  const ui::TableResult drawn = ui::VirtualTable::draw(
      {i_spec.id, columns, i_list.scroll, i_list.selection, i_list.jumpTo,
       i_spec.maxLines, i_spec.borders},
      source, i_look, o_memory.table);

  if (drawn.resize && drawn.resize->column < o_memory.widths.size()) {
    o_memory.widths[drawn.resize->column] = drawn.resize->width;
  }
  const bool openMenu = std::exchange(o_memory.menuAsked, drawn.menu);
  const RowMenuResult menu = RowMenu::draw(
      {openMenu, i_list, i_spec.bookmarks, i_spec.offersLineActions}, i_look);

  RowTableResult result;
  result.report = RowList::news(
      i_list, {drawn.scroll, drawn.visible, drawn.selection, drawn.fits});
  result.copy =
      drawn.copy ? std::optional(RowsCopyPressed{*drawn.copy}) : menu.copy;
  result.pressed = drawn.pressed;
  result.bookmark = menu.bookmark;
  result.time = menu.time;
  // The frame that brings the menu up must come although no input may.
  result.animating = drawn.animating || drawn.menu;
  return result;
}

}  // namespace iv::logcat
