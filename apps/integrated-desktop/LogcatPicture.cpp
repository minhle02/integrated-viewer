#include "LogcatPicture.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <thread>
#include <variant>

#include "iv/logcat/app/stream/StreamUpdate.h"
#include "iv/ui/UserColor.h"

namespace iv::integrated {
namespace {

// Whether the load, and the search if one is wanted, are over and the rows in
// view have arrived. A stream is never over: it is ready once it has rows.
bool isReady(const logcat::AppState& i_state, const bool i_searches) {
  if (logcat::StreamUpdate::isShown(i_state.stream)) {
    return i_state.log.rows.rowCount > 0U && !i_state.log.rows.pending &&
           std::holds_alternative<logcat::RowsShowing>(
               i_state.log.rows.phase) &&
           !i_state.log.rows.held.empty();
  }
  if (i_state.files.open.empty()) {
    return true;
  }
  if (!std::holds_alternative<logcat::FilesLoaded>(i_state.files.phase) ||
      (i_searches &&
       !std::holds_alternative<logcat::SearchDone>(i_state.search.phase))) {
    return false;
  }
  return !i_state.log.rows.pending &&
         std::holds_alternative<logcat::RowsShowing>(i_state.log.rows.phase) &&
         !i_state.search.results.pending;
}

// Adds a filter on a tag: a color, or one that hides the tag.
void addFilter(mvu::Runtime<logcat::AppUpdate>& o_runtime,
               const logcat::FilterKind i_kind, const std::string& i_tag) {
  logcat::FilterItem item;
  item.filter.kind = i_kind;
  item.filter.when.tag = logcat::TextMatch{i_tag, false};
  if (i_kind == logcat::FILTER_KIND_COLOR) {
    item.color = ui::UserColor{ui::USER_HUE_CYAN, ui::USER_SHADE_TRUE};
  }
  o_runtime.dispatch(logcat::ToFilters{logcat::FilterAdded{item}});
}

}  // namespace

bool LogcatPicture::setUp(
    ui::Window& o_window, mvu::Runtime<logcat::AppUpdate>& o_runtime,
    const Options& i_options, const std::function<void()>& i_draw,
    const std::chrono::steady_clock::time_point i_deadline) {
  const auto wake = o_window.waker();
  // Draws frames until i_done holds for 5 frames, or the deadline.
  const auto until = [&](const auto& i_done) {
    uint32_t settled = 0U;
    while (settled < 5U && std::chrono::steady_clock::now() < i_deadline) {
      wake();  // a hidden window gets no input to wake it
      if (!o_window.frame(i_draw)) {
        return false;
      }
      settled = i_done() ? settled + 1U : 0U;
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return settled >= 5U;
  };
  const auto loaded = [&] { return isReady(o_runtime.state(), false); };
  const auto ready = [&] {
    return isReady(o_runtime.state(), i_options.search.has_value());
  };

  bool reached = until(loaded);
  if (i_options.stream) {
    reached = until([&] {
      return logcat::StreamUpdate::canStart(o_runtime.state().stream);
    });
    o_runtime.dispatch(logcat::ToStream{logcat::StreamStartPressed{}});
    reached =
        reached && until([&] {
          return logcat::StreamUpdate::isShown(o_runtime.state().stream) &&
                 loaded();
        });
  }
  // Before any filter, so that one it hides is greyed out.
  if (i_options.bookmark) {
    const auto& held = o_runtime.state().log.rows.held;
    for (size_t index = 0U; index < std::min<size_t>(held.size(), 2U);
         ++index) {
      o_runtime.dispatch(
          logcat::ToBookmarks{logcat::BookmarkAdded{held[index]}});
    }
  }
  if (i_options.colorTag) {
    addFilter(o_runtime, logcat::FILTER_KIND_COLOR, *i_options.colorTag);
  }
  if (i_options.hideTag) {
    addFilter(o_runtime, logcat::FILTER_KIND_NEGATIVE, *i_options.hideTag);
  }
  if (i_options.colorTag || i_options.hideTag) {
    o_runtime.dispatch(logcat::ToFilters{logcat::FiltersApplyPressed{}});
    reached = until(loaded);
  }
  if (i_options.quickMessage) {
    o_runtime.dispatch(logcat::ToFilters{logcat::QuickEdited{
        {}, {}, {}, logcat::TextMatch{*i_options.quickMessage, true}}});
    o_runtime.dispatch(logcat::ToFilters{logcat::QuickApplyPressed{}});
    reached = until(loaded);
  }
  if (i_options.search) {
    // As the option has always been: a regular expression.
    o_runtime.dispatch(logcat::ToSearch{logcat::SearchRegexSet{true}});
    o_runtime.dispatch(
        logcat::ToSearch{logcat::SearchEdited{{*i_options.search, true}}});
    o_runtime.dispatch(logcat::ToSearch{logcat::SearchPressed{}});
    reached = until(ready);
  }
  if (i_options.select) {
    const logcat::RowListState& rows = o_runtime.state().log.rows;
    o_runtime.dispatch(logcat::ToLog{logcat::RowsReported{
        rows.scroll, rows.visible, ui::TableSelection{1U, 1U}}});
    reached = until(ready);
  }
  if (i_options.pause) {
    o_runtime.dispatch(logcat::ToStream{logcat::StreamPausePressed{}});
    reached = until(ready);
  }
  return reached;
}

}  // namespace iv::integrated
