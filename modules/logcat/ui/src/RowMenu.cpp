#include "iv/logcat/ui/RowMenu.h"

#include <array>
#include <deque>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "iv/logcat/api/RowText.h"
#include "iv/logcat/app/bookmarks/BookmarkLimit.h"
#include "iv/logcat/app/bookmarks/BookmarkList.h"
#include "iv/logcat/app/copy/CopyAs.h"
#include "iv/logcat/app/rows/RowList.h"
#include "iv/logcat/app/rows/SelectedLines.h"
#include "iv/logcat/core/TimeLimits.h"
#include "iv/logcat/ui/Format.h"
#include "iv/ui/ContextMenu.h"
#include "iv/ui/TableSelect.h"

namespace iv::logcat {
namespace {

// The words for each field, by CopyField.
constexpr std::array<std::string_view, COPY_FIELD_MAX> FIELD_NAMES = {
    "Line", "File name", "Time", "PID", "TID", "Level", "Tag", "Message"};

// The fields offered, in their order. The less used are in sub-menus.
constexpr std::array FIELDS = {COPY_FIELD_FILE, COPY_FIELD_TAG,
                               COPY_FIELD_MESSAGE};
constexpr std::array MORE_FIELDS = {COPY_FIELD_TIME, COPY_FIELD_PID,
                                    COPY_FIELD_TID, COPY_FIELD_LEVEL};
// Not the level: filters choose levels with buttons, and have no box for it.
constexpr std::array FILTERS = {COPY_FIELD_TAG};
constexpr std::array MORE_FILTERS = {COPY_FIELD_MESSAGE, COPY_FIELD_PID,
                                     COPY_FIELD_TID};

// "3 lines", or "first 10,000 lines" when the copy takes fewer than selected.
std::string linesOf(const uint64_t i_count) {
  if (i_count > SelectedLines::MOST) {
    return std::format("first {} lines", Format::count(SelectedLines::MOST));
  }
  return std::format("{} {}", Format::count(i_count),
                     i_count == 1U ? "line" : "lines");
}

// How the item that bookmarks is to be worded, and whether it can be chosen.
struct BookmarkItem {
  std::string label;
  bool disabled = false;
};

// For i_line, which is null if its row has not arrived.
BookmarkItem bookmarkItem(const Row* const i_line,
                          const BookmarksState& i_bookmarks) {
  const BookmarkChoice choice = BookmarkList::choiceFor(i_bookmarks, i_line);
  if (choice == BOOKMARK_CHOICE_ALREADY) {
    return {"Already bookmarked", true};
  }
  if (choice == BOOKMARK_CHOICE_FULL) {
    return {std::format("Bookmarks full ({} of {})", MOST_BOOKMARKS,
                        MOST_BOOKMARKS),
            true};
  }
  return {"Bookmark line", choice == BOOKMARK_CHOICE_NOT_LOADED};
}

// Whether the time filter can start or end at the line.
bool hasTime(const Row* const i_line) {
  return i_line != nullptr &&
         TimePoints::read({RowText::of(*i_line, i_line->date),
                           RowText::of(*i_line, i_line->clockTime)})
             .has_value();
}

TimeEntry entryOf(const Row& i_line) {
  // The time filter goes to the millisecond. A log can write more digits.
  constexpr size_t CLOCK_SIZE = 12U;  // HH:MM:SS.mmm
  return {std::string(RowText::of(i_line, i_line.date)),
          std::string(
              RowText::of(i_line, i_line.clockTime).substr(0U, CLOCK_SIZE))};
}

// The lines at the two ends of the selection. Null for one not at hand.
struct Ends {
  const Row* first = nullptr;
  const Row* last = nullptr;
};

// "09:00:01.000 - 09:00:05.000", with the days if they are not the same.
std::string rangeText(const TimeRangePicked& i_range) {
  const auto& [from, to] = i_range;
  if (from.day == to.day) {
    return std::format("{} - {}", from.clock, to.clock);
  }
  return std::format("{} {} - {} {}", from.day, from.clock, to.day, to.clock);
}

// What an item of the menu does.
struct Action {
  std::optional<CopyAs> copy = std::nullopt;  // none for a bookmark, a sub-menu
  bool bookmark = false;
  std::optional<TimeMsg> time = std::nullopt;
  // For a sub-menu: the fields of its items, which copy as `filter` says.
  std::span<const CopyField> inside = {};
  bool filter = false;
};

// The items of the menu, and what each does. They point into the labels.
class Items {
 public:
  explicit Items(const uint64_t i_lineCount) : m_lines(linesOf(i_lineCount)) {}

  void copy() {
    m_items.push_back(
        {.label = keep(std::format("Copy {}", m_lines)), .shortcut = "⌘C"});
    m_actions.push_back({.copy = CopyAs{}});
  }

  void bookmark(const BookmarkItem& i_item) {
    m_items.push_back({.label = keep(i_item.label),
                       .disabled = i_item.disabled,
                       .separated = true});
    m_actions.push_back({.bookmark = true});
  }

  // A limit for the time filter. i_line is null if its row has not arrived.
  void time(const Row* const i_line) {
    const bool isOff = !hasTime(i_line);
    const TimeEntry entry = isOff ? TimeEntry{} : entryOf(*i_line);
    m_items.push_back(
        {.label = "Show from this time", .disabled = isOff, .separated = true});
    m_actions.push_back(
        {.time = TimeLinePicked{TIME_SIDE_FROM, entry.day, entry.clock}});
    m_items.push_back({.label = "Show up to this time", .disabled = isOff});
    m_actions.push_back(
        {.time = TimeLinePicked{TIME_SIDE_TO, entry.day, entry.clock}});
  }

  // Both limits for the time filter, from the first line to the last.
  void range(const Ends& i_ends) {
    if (!hasTime(i_ends.first) || !hasTime(i_ends.last)) {
      m_items.push_back(
          {.label = "Show in this range", .disabled = true, .separated = true});
      m_actions.emplace_back();
      return;
    }
    const TimeRangePicked range{entryOf(*i_ends.first), entryOf(*i_ends.last)};
    m_items.push_back(
        {.label = keep(std::format("Show in this range: {}", rangeText(range))),
         .separated = true});
    m_actions.push_back({.time = range});
  }

  // A group of copies of these fields, then a sub-menu of the others.
  void copies(const std::span<const CopyField> i_fields,
              const std::span<const CopyField> i_more,
              const std::string_view i_moreLabel, const bool i_filter) {
    for (const CopyField field : i_fields) {
      ui::MenuItem item = copyItem(field, i_filter);
      item.separated = field == i_fields.front();
      m_items.push_back(item);
      m_actions.push_back({.copy = CopyAs{field, i_filter}});
    }
    std::vector<ui::MenuItem>& more = m_subMenus.emplace_back();
    for (const CopyField field : i_more) {
      more.push_back(copyItem(field, i_filter));
    }
    m_items.push_back({.label = i_moreLabel, .items = more});
    m_actions.push_back({.inside = i_more, .filter = i_filter});
  }

  [[nodiscard]] std::span<const ui::MenuItem> items() const { return m_items; }

  // What the item chosen asks for.
  [[nodiscard]] RowMenuResult resultOf(const ui::ContextMenuResult& i_menu,
                                       const std::vector<ui::RowRange>& i_rows,
                                       const Row* const i_line) const {
    RowMenuResult result;
    if (!i_menu.chosen || *i_menu.chosen >= m_actions.size()) {
      return result;
    }
    const Action& action = m_actions[*i_menu.chosen];
    if (i_menu.chosenInside && *i_menu.chosenInside < action.inside.size()) {
      result.copy = RowsCopyPressed{
          i_rows, {action.inside[*i_menu.chosenInside], action.filter}};
    } else if (action.copy) {
      result.copy = RowsCopyPressed{i_rows, *action.copy};
    } else if (action.bookmark && i_line != nullptr) {
      result.bookmark = *i_line;
    } else {
      result.time = action.time;
    }
    return result;
  }

 private:
  ui::MenuItem copyItem(const CopyField i_field, const bool i_filter) {
    const std::string_view name = FIELD_NAMES.at(i_field);
    return {.label = keep(
                i_filter ? std::format("Copy {} as filter: {}", m_lines, name)
                         : std::format("Copy {} as: {}", m_lines, name))};
  }

  // A deque keeps each label in its place as more are added.
  std::string_view keep(std::string i_label) {
    return m_labels.emplace_back(std::move(i_label));
  }

  std::string m_lines;
  std::deque<std::string> m_labels;
  std::deque<std::vector<ui::MenuItem>> m_subMenus;
  std::vector<ui::MenuItem> m_items;
  std::vector<Action> m_actions;  // by item
};

}  // namespace

RowMenuResult RowMenu::draw(const RowMenuInput& i_input,
                            const ui::Look& i_look) {
  std::vector<ui::RowRange> rows;
  uint64_t count = 0U;
  if (i_input.list.selection) {
    rows = ui::TableSelect::ranges(*i_input.list.selection);
    count = ui::TableSelect::count(*i_input.list.selection);
  }
  Items items(count);
  const Row* line = nullptr;  // the one line selected, if it is one
  if (i_input.list.selection) {
    items.copy();
    if (count == 1U && i_input.offersLineActions) {
      line = RowList::at(i_input.list, rows.front().first);
      items.bookmark(bookmarkItem(line, i_input.bookmarks));
      items.time(line);
    } else if (count > 1U && i_input.offersLineActions) {
      const ui::RowRange& end = rows.back();
      items.range(
          {SelectedLines::at(i_input.list, rows.front().first),
           SelectedLines::at(i_input.list, end.first + end.count - 1U)});
    }
    items.copies(FIELDS, MORE_FIELDS, "More fields", false);
    items.copies(FILTERS, MORE_FILTERS, "More filters", true);
  }
  const ui::ContextMenuResult menu = ui::ContextMenu::draw(
      {.id = "row-menu", .open = i_input.open, .items = items.items()}, i_look);
  return items.resultOf(menu, rows, line);
}

}  // namespace iv::logcat
