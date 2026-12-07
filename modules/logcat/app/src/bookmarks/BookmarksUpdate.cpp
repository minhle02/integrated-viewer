#include "iv/logcat/app/bookmarks/BookmarksUpdate.h"

#include <expected>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/app/bookmarks/BookmarkLimit.h"
#include "iv/logcat/app/bookmarks/BookmarkList.h"
#include "iv/logcat/app/filters/FilterLayers.h"
#include "iv/logcat/core/FilterEvaluator.h"
#include "iv/logcat/core/LogLine.h"
#include "iv/logcat/core/LogLineParser.h"

namespace iv::logcat {
namespace {

using Outs = std::vector<BookmarksOut>;

// Whether the layer lets the line through, as the engine decides it. A layer
// that does not compile, which one the engine took does not, lets every line
// through.
bool passes(const std::optional<LogLine>& i_parsed,
            std::expected<FilterEvaluator, FilterError>& o_layer) {
  return !o_layer || (i_parsed && o_layer->isVisible(*i_parsed));
}

// Says of each bookmark whether the filters hide it: a line shown has passed
// layer 1 and layer 2, each with an evaluator of its own, as in the engine.
void judge(BookmarksState& o_state) {
  auto list =
      FilterEvaluator::create(FilterLayers::filtersLayer(o_state.filters));
  auto quick =
      FilterEvaluator::create(FilterLayers::quickLayer(o_state.filters.quick));
  for (Bookmark& bookmark : o_state.items) {
    const std::optional<LogLine> parsed =
        LogLineParser::parse(bookmark.line.line);
    bookmark.hidden =
        (list || quick) && !(passes(parsed, list) && passes(parsed, quick));
  }
}

// One function for each message. A message without one stops the build.

void on(const BookmarkAdded& i_msg, BookmarksState& o_state, Outs&) {
  if (o_state.items.size() >= MOST_BOOKMARKS ||
      BookmarkList::find(o_state, i_msg.line.id) != nullptr) {
    return;
  }
  o_state.items.push_back({i_msg.line});
  judge(o_state);
}

void on(const BookmarkRemoved& i_msg, BookmarksState& o_state, Outs&) {
  if (const Bookmark* const found = BookmarkList::find(o_state, i_msg.id)) {
    o_state.items.erase(o_state.items.begin() + (found - o_state.items.data()));
  }
}

void on(const BookmarkPressed& i_msg, const BookmarksState& i_state,
        Outs& o_out) {
  const Bookmark* const found = BookmarkList::find(i_state, i_msg.id);
  if (found != nullptr && !found->hidden) {
    o_out.emplace_back(BookmarkOpened{i_msg.id});
  }
}

void on(const BookmarksFiltered& i_msg, BookmarksState& o_state, Outs&) {
  o_state.filters = i_msg.filters;
  judge(o_state);
}

void on(const BookmarksCleared&, BookmarksState& o_state, Outs&) {
  o_state.items.clear();
}

}  // namespace

mvu::Step<BookmarksState, BookmarksOut> BookmarksUpdate::apply(
    BookmarksState i_state, const BookmarksMsg& i_msg) {
  Outs out;
  std::visit([&i_state, &out](const auto& i_one) { on(i_one, i_state, out); },
             i_msg);
  return {std::move(i_state), std::move(out)};
}

}  // namespace iv::logcat
