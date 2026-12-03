#include "iv/logcat/ui/BookmarkPanel.h"

#include <imgui.h>

#include <format>
#include <string>

#include "iv/logcat/app/bookmarks/BookmarkLimit.h"
#include "iv/logcat/engine/RowText.h"
#include "iv/logcat/ui/Format.h"
#include "iv/ui/ListRow.h"
#include "iv/ui/SidePanel.h"
#include "iv/ui/Text.h"

namespace iv::logcat {
namespace {

// Bookmarks shown before the list scrolls.
constexpr float SHOWN = 7.0F;

void bookmarkRow(const Bookmark& i_bookmark, const ui::Look& i_look,
                 const mvu::Dispatch<BookmarksMsg>& i_dispatch) {
  const Row& line = i_bookmark.line;
  const std::string id =
      std::format("bookmark{}:{}", line.id.segment, line.id.line);
  const std::string number = Format::count(line.lineNumber + 1U);
  const std::string words = std::format("{}: {}", RowText::of(line, line.tag),
                                        RowText::of(line, line.message));
  const ui::ListRowResult result =
      ui::ListRow::draw({.id = id.c_str(),
                         .label = words,
                         .prefix = number,
                         .monospace = true,
                         .disabled = i_bookmark.hidden,
                         .removable = true},
                        i_look);
  if (result.clicked) {
    i_dispatch.send(BookmarkPressed{line.id});
  }
  if (result.removed) {
    i_dispatch.send(BookmarkRemoved{line.id});
  }
}

}  // namespace

float BookmarkPanel::height() {
  return ui::CONTROL_HEIGHT + ui::SPACING_8 + SHOWN * ui::CONTROL_HEIGHT;
}

void BookmarkPanel::draw(const BookmarksState& i_state, const ui::Look& i_look,
                         const mvu::Dispatch<BookmarksMsg>& i_dispatch) {
  ui::SidePanel::header("Bookmarks", i_look, [&] {
    const std::string count =
        std::format("{} / {}", i_state.items.size(), MOST_BOOKMARKS);
    ui::Text::draw({.text = count, .kind = ui::TEXT_KIND_DIM}, i_look);
  });
  if (i_state.items.empty()) {
    ui::Text::draw({.text = "Right-click a line to bookmark it.",
                    .kind = ui::TEXT_KIND_DIM,
                    .wrap = true,
                    .margin = ui::SPACING_8},
                   i_look);
    return;
  }
  ImGui::BeginChild("list", ImVec2(0.0F, 0.0F));
  for (const Bookmark& bookmark : i_state.items) {
    bookmarkRow(bookmark, i_look, i_dispatch);
  }
  ImGui::EndChild();
}

}  // namespace iv::logcat
