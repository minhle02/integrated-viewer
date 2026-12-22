#include "iv/logcat/client/TableControl.h"

#include <algorithm>
#include <cmath>

#include "iv/logcat/app/rows/RowList.h"
#include "iv/ui/TableScroll.h"
#include "iv/ui/TableSelect.h"

namespace iv::logcat {
namespace {

// Where the view and the selection are before the user does anything, as
// VirtualTable works them out each frame.
RowsReported settled(const RowListState& i_list,
                     const ui::TableExtent& i_extent) {
  RowsReported now{ui::TableScroll::settle(i_list.scroll, i_extent),
                   {},
                   ui::TableSelect::clamp(i_list.selection, i_extent)};
  if (i_list.jumpTo) {
    now.scroll = ui::TableScroll::jump(now.scroll, *i_list.jumpTo, i_extent);
  }
  return now;
}

void move(const double i_rows, const ui::TableExtent& i_extent,
          RowsReported& o_now) {
  o_now.scroll = ui::TableScroll::move(o_now.scroll, i_rows, i_extent);
}

// The arrows move the selection, which the view follows, or scroll the view
// when nothing is selected.
void step(const SelectionStepped& i_step, const ui::TableExtent& i_extent,
          RowsReported& o_now) {
  if (!o_now.selection) {
    move(i_step.up ? -1.0 : 1.0, i_extent, o_now);
    return;
  }
  o_now.selection = ui::TableSelect::step(
      o_now.selection, i_step.up ? ui::SELECT_STEP_UP : ui::SELECT_STEP_DOWN,
      i_step.extend, i_extent);
  if (o_now.selection) {
    o_now.scroll = ui::TableScroll::reveal(o_now.scroll,
                                           o_now.selection->cursor, i_extent);
  }
}

}  // namespace

TableOutcome TableControl::apply(const RowListState& i_list,
                                 const TableGesture& i_gesture) {
  if (const auto* const resized = std::get_if<TableResized>(&i_gesture)) {
    m_visibleRows = resized->visibleRows;
    m_track = resized->track;
    return {settle(i_list), std::nullopt};
  }
  if (std::holds_alternative<ThumbReleased>(i_gesture)) {
    m_drag.reset();
    return {};
  }
  if (m_visibleRows <= 0.0) {
    return {};  // nothing is shown to act on
  }
  const ui::TableExtent extent{i_list.rowCount, m_visibleRows};
  RowsReported now = settled(i_list, extent);
  TableOutcome outcome;
  if (const auto* const scrolled = std::get_if<TableScrolled>(&i_gesture)) {
    move(scrolled->rows, extent, now);
  } else if (const auto* const paged = std::get_if<TablePaged>(&i_gesture)) {
    const double page = std::max(1.0, std::floor(m_visibleRows) - 1.0);
    move(paged->up ? -page : page, extent, now);
  } else if (const auto* const ended = std::get_if<TableToEnd>(&i_gesture)) {
    now.scroll = ui::TableScroll::moveTo(
        now.scroll,
        ended->bottom ? ui::TableScroll::end(extent) : ui::ScrollPosition{},
        extent);
  } else if (const auto* const dragged =
                 std::get_if<ThumbDragged>(&i_gesture)) {
    if (!m_drag) {
      m_drag = extent;
    }
    if (const auto thumb = ui::TableScroll::thumb({}, *m_drag, m_track)) {
      // Dragged to the bottom means the newest row, also if more have come.
      now.scroll = ui::TableScroll::moveTo(
          now.scroll,
          dragged->top >= m_track.length - thumb->height
              ? ui::TableScroll::end(extent)
              : ui::TableScroll::atThumb(dragged->top, *m_drag, m_track),
          extent);
    }
  } else if (const auto* const pressed = std::get_if<RowPressed>(&i_gesture)) {
    if (pressed->row < extent.rowCount) {
      now.selection = pressed->toggle
                          ? ui::TableSelect::toggle(now.selection, pressed->row,
                                                    pressed->extend)
                          : ui::TableSelect::click(now.selection, pressed->row,
                                                   pressed->extend);
      // So that rows do not move away from what was clicked.
      now.scroll.following = false;
      if (!pressed->toggle && !pressed->extend) {
        outcome.pressed = pressed->row;
      }
    }
  } else if (const auto* const to = std::get_if<RowDragged>(&i_gesture)) {
    // Scrolling down to the end must not start following, which would move
    // rows away under a selection being made.
    now.scroll.following = false;
    if (extent.rowCount > 0U) {
      now.selection = ui::TableSelect::dragTo(
          now.selection, std::min(to->row, extent.rowCount - 1U));
    }
  } else if (const auto* const menu = std::get_if<RowMenuOpened>(&i_gesture)) {
    if (menu->row < extent.rowCount) {
      if (!now.selection ||
          !ui::TableSelect::contains(*now.selection, menu->row)) {
        now.selection = ui::TableSelect::click(now.selection, menu->row, false);
      }
      now.scroll.following = false;
    }
  } else if (const auto* const stepped =
                 std::get_if<SelectionStepped>(&i_gesture)) {
    step(*stepped, extent, now);
  }
  now.visible = ui::TableScroll::visible(now.scroll.position, extent);
  outcome.report = RowList::news(i_list, now);
  return outcome;
}

std::optional<RowsReported> TableControl::settle(
    const RowListState& i_list) const {
  if (m_visibleRows <= 0.0) {
    return std::nullopt;
  }
  const ui::TableExtent extent{i_list.rowCount, m_visibleRows};
  RowsReported now = settled(i_list, extent);
  now.visible = ui::TableScroll::visible(now.scroll.position, extent);
  return RowList::news(i_list, now);
}

std::optional<ui::ScrollThumb> TableControl::thumb(
    const RowListState& i_list) const {
  if (m_visibleRows <= 0.0 || m_track.length <= 0.0) {
    return std::nullopt;
  }
  const ui::TableExtent extent =
      m_drag.value_or(ui::TableExtent{i_list.rowCount, m_visibleRows});
  return ui::TableScroll::thumb(i_list.scroll.position, extent, m_track);
}

}  // namespace iv::logcat
