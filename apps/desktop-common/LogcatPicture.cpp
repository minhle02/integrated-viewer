#include "LogcatPicture.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>

#include "iv/base/Log.h"
#include "iv/logcat/app/stream/StreamUpdate.h"
#include "iv/logcat/app/time/TimeUpdate.h"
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

// The parts of the state that isReady reads, for the log: the index of each
// phase is the place of its type in the variant.
std::string describe(const logcat::AppState& i_state) {
  return std::format(
      "files open {}, files phase {}, rows {} phase {} pending {}, search "
      "phase {}, results pending {}",
      i_state.files.open.size(), i_state.files.phase.index(),
      i_state.log.rows.rowCount, i_state.log.rows.phase.index(),
      i_state.log.rows.pending.has_value(), i_state.search.phase.index(),
      i_state.search.results.pending.has_value());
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

// Draws frames until i_done holds for 5 frames, or i_deadline, and logs the
// step. A function, not a lambda in setUp, so that a log names it.
bool waitUntil(ui::Window& o_window,
               const mvu::Runtime<logcat::AppUpdate>& i_runtime,
               const std::function<void()>& i_draw,
               const std::chrono::steady_clock::time_point i_deadline,
               const std::string_view i_step,
               const std::function<bool()>& i_done) {
  const auto wake = o_window.waker();
  IV_LOG_INFO("picture: waits for {}: {}", i_step, describe(i_runtime.state()));
  uint32_t settled = 0U;
  uint32_t frames = 0U;
  while (settled < 5U && std::chrono::steady_clock::now() < i_deadline) {
    wake();  // a hidden window gets no input to wake it
    if (!o_window.frame(i_draw)) {
      IV_LOG_WARNING("picture: the window closed at {}", i_step);
      return false;
    }
    ++frames;
    settled = i_done() ? settled + 1U : 0U;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  const bool done = settled >= 5U;
  if (done) {
    IV_LOG_INFO("picture: {} after {} frames", i_step, frames);
  } else {
    IV_LOG_WARNING("picture: no {} after {} frames: {}", i_step, frames,
                   describe(i_runtime.state()));
  }
  return done;
}

}  // namespace

bool LogcatPicture::setUp(
    ui::Window& o_window, mvu::Runtime<logcat::AppUpdate>& o_runtime,
    const Options& i_options, const std::function<void()>& i_draw,
    const std::chrono::steady_clock::time_point i_deadline) {
  // Draws frames until i_done holds for 5 frames, or the deadline.
  const auto until = [&](const std::string_view i_step,
                         const std::function<bool()>& i_done) {
    return waitUntil(o_window, o_runtime, i_draw, i_deadline, i_step, i_done);
  };
  const auto loaded = [&] { return isReady(o_runtime.state(), false); };
  const auto ready = [&] {
    return isReady(o_runtime.state(), i_options.search.has_value());
  };

  if (i_options.lines) {
    for (const logcat::LogViewKind view :
         {logcat::LOG_VIEW_KIND_PAGE, logcat::LOG_VIEW_KIND_WIDGET}) {
      o_runtime.dispatch(logcat::MaxLinesSet{view, *i_options.lines});
    }
  }
  bool reached = until("the load", loaded);
  if (i_options.stream) {
    reached = until("a stream that can start", [&] {
      return logcat::StreamUpdate::canStart(o_runtime.state().stream);
    });
    o_runtime.dispatch(logcat::ToStream{logcat::StreamStartPressed{}});
    reached =
        reached && until("the stream", [&] {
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
    reached = until("the filters", loaded);
  }
  if (i_options.from || i_options.to) {
    for (const auto& [side, clock] :
         {std::pair{logcat::TIME_SIDE_FROM, &i_options.from},
          {logcat::TIME_SIDE_TO, &i_options.to}}) {
      o_runtime.dispatch(
          logcat::ToTime{logcat::TimeClockEdited{side, clock->value_or("")}});
    }
    o_runtime.dispatch(logcat::ToTime{logcat::TimeApplyPressed{}});
    reached = until("the time filter", [&] {
      return logcat::TimeUpdate::isOn(o_runtime.state().time) && loaded();
    });
  }
  if (i_options.quickMessage) {
    o_runtime.dispatch(logcat::ToFilters{logcat::QuickEdited{
        {}, {}, {}, logcat::TextMatch{*i_options.quickMessage, true}}});
    o_runtime.dispatch(logcat::ToFilters{logcat::QuickApplyPressed{}});
    reached = until("the quick filter", loaded);
  }
  if (i_options.search) {
    // As the option has always been: a regular expression.
    IV_LOG_INFO("picture: searches for {}", *i_options.search);
    o_runtime.dispatch(logcat::ToSearch{logcat::SearchRegexSet{true}});
    o_runtime.dispatch(
        logcat::ToSearch{logcat::SearchEdited{{*i_options.search, true}}});
    o_runtime.dispatch(logcat::ToSearch{logcat::SearchPressed{}});
    IV_LOG_INFO("picture: the search is pressed: {}",
                describe(o_runtime.state()));
    reached = until("the search", ready);
  }
  if (i_options.select) {
    const logcat::RowListState& rows = o_runtime.state().log.rows;
    o_runtime.dispatch(logcat::ToLog{logcat::RowsReported{
        rows.scroll, rows.visible, ui::TableSelection{1U, 1U}}});
    reached = until("the selection", ready);
  }
  if (i_options.pause) {
    o_runtime.dispatch(logcat::ToStream{logcat::StreamPausePressed{}});
    reached = until("the pause", ready);
  }
  return reached;
}

}  // namespace iv::integrated
