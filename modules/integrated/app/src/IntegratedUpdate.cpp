#include "iv/integrated/app/IntegratedUpdate.h"

#include <algorithm>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "iv/mvu/Overloaded.h"

namespace iv::integrated {

WidgetSet IntegratedUpdate::widgetsOf(const Layout i_layout) {
  if (i_layout >= LAYOUT_MAX) {
    return {};
  }
  const LayoutGrid& grid = LAYOUTS.at(i_layout);
  WidgetSet widgets = WidgetSet().set(grid.top).set(grid.lowerLeft);
  if (grid.lowerRight) {
    widgets.set(*grid.lowerRight);
  }
  return widgets;
}

bool IntegratedUpdate::showsLog(const State& i_state) {
  return i_state.page == PAGE_LOGCAT ||
         (i_state.page == PAGE_INTEGRATED &&
          widgetsOf(i_state.layout).test(WIDGET_LOGCAT));
}

WidgetSet IntegratedUpdate::stopping(const State& i_state,
                                     const Layout i_layout) {
  WidgetSet gone = widgetsOf(i_state.layout) & ~widgetsOf(i_layout);
  gone.reset(WIDGET_LOGCAT);
  return gone & i_state.active;
}

mvu::Step<IntegratedUpdate::State, IntegratedUpdate::Out>
IntegratedUpdate::apply(State i_state, const Msg& i_msg) {
  State state = std::move(i_state);
  std::vector<Out> out;
  std::visit(mvu::Overloaded{
                 [&](const PagePicked& i_picked) {
                   if (i_picked.page >= state.home &&
                       i_picked.page < PAGE_MAX &&
                       i_picked.page != PAGE_PLUGIN) {
                     state.page = i_picked.page;
                   }
                 },
                 [&](const PluginPagePicked& i_picked) {
                   state.page = PAGE_PLUGIN;
                   state.pluginPage = i_picked.page;
                 },
                 [&](const PluginPagesChanged& i_changed) {
                   if (state.page == PAGE_PLUGIN &&
                       std::ranges::find(i_changed.pages, state.pluginPage) ==
                           i_changed.pages.end()) {
                     state.page = state.home;
                     state.pluginPage = {};
                   }
                 },
                 [&](const LayoutPicked& i_picked) {
                   if (i_picked.layout >= LAYOUT_MAX ||
                       i_picked.layout == state.layout || state.pending) {
                     return;
                   }
                   if (stopping(state, i_picked.layout).none()) {
                     state.layout = i_picked.layout;
                     out.emplace_back(KeepLayout{state.layout});
                   } else {
                     state.pending = i_picked.layout;
                   }
                 },
                 [&](const LayoutConfirmed&) {
                   if (!state.pending) {
                     return;
                   }
                   const Layout picked = state.pending.value_or(state.layout);
                   const WidgetSet stop = stopping(state, picked);
                   state.layout = picked;
                   state.pending.reset();
                   if (stop.any()) {
                     out.emplace_back(StopWidgets{stop});
                   }
                   out.emplace_back(KeepLayout{state.layout});
                 },
                 [&](const LayoutCancelled&) { state.pending.reset(); },
                 [&](const AlignPicked& i_picked) {
                   if (i_picked.mirror >= MIRROR_MAX ||
                       i_picked.align >= PICTURE_ALIGN_MAX ||
                       state.aligns.at(i_picked.mirror) == i_picked.align) {
                     return;
                   }
                   state.aligns.at(i_picked.mirror) = i_picked.align;
                   out.emplace_back(KeepAlign{i_picked.mirror, i_picked.align});
                 },
                 [&](const WidgetsActive& i_changed) {
                   state.active = i_changed.active;
                 },
             },
             i_msg);
  return {state, std::move(out)};
}

}  // namespace iv::integrated
