#include "iv/logcat/ui/RowMenu.h"

#include <format>
#include <string>
#include <vector>

#include "iv/logcat/app/bookmarks/BookmarkLimit.h"
#include "iv/logcat/app/bookmarks/BookmarkList.h"
#include "iv/logcat/app/rows/RowList.h"
#include "iv/logcat/app/rows/SelectedLines.h"
#include "iv/logcat/ui/Format.h"
#include "iv/ui/ContextMenu.h"
#include "iv/ui/TableSelect.h"

namespace iv::logcat {
namespace {

// By where they stand in the menu.
constexpr size_t COPY = 0U;
constexpr size_t BOOKMARK = 1U;

std::string copyLabel(const uint64_t i_count) {
  if (i_count > SelectedLines::MOST) {
    return std::format("Copy first {} lines",
                       Format::count(SelectedLines::MOST));
  }
  return std::format("Copy {} {}", Format::count(i_count),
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

}  // namespace

RowMenuResult RowMenu::draw(const RowMenuInput& i_input,
                            const ui::Look& i_look) {
  std::vector<ui::MenuItem> items;
  ui::RowRange rows;
  const Row* line = nullptr;  // the one line selected, if it is one
  std::string copy;
  BookmarkItem bookmark;
  if (i_input.list.selection) {
    rows = ui::TableSelect::rows(*i_input.list.selection);
    copy = copyLabel(rows.count);
    items.push_back({.label = copy, .shortcut = "⌘C"});
    if (rows.count == 1U && i_input.offerBookmark) {
      line = RowList::at(i_input.list, rows.first);
      bookmark = bookmarkItem(line, i_input.bookmarks);
      items.push_back({.label = bookmark.label,
                       .disabled = bookmark.disabled,
                       .separated = true});
    }
  }
  const ui::ContextMenuResult menu = ui::ContextMenu::draw(
      {.id = "row-menu", .open = i_input.open, .items = items}, i_look);

  RowMenuResult result;
  if (menu.chosen == COPY) {
    result.copy = rows;
  } else if (menu.chosen == BOOKMARK && line != nullptr) {
    result.bookmark = *line;
  }
  return result;
}

}  // namespace iv::logcat
