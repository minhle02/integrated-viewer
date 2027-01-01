#include "iv/logcat/ui/LogcatWidgetView.h"

#include <imgui.h>

#include <algorithm>
#include <cstddef>
#include <format>
#include <string>

#include "iv/logcat/app/AppUpdate.h"
#include "iv/logcat/app/time/TimeText.h"
#include "iv/logcat/ui/LogView.h"
#include "iv/logcat/ui/StatusLine.h"
#include "iv/logcat/ui/StreamControls.h"
#include "iv/ui/Button.h"
#include "iv/ui/Icons.h"
#include "iv/ui/Text.h"
#include "iv/ui/Toolbar.h"

namespace iv::logcat {
namespace {

// The filters of the list that the engine has on, which are all but the color
// filters.
size_t filtersOn(const FiltersState& i_filters) {
  return static_cast<size_t>(
      std::ranges::count(i_filters.applied.filters, true, &Filter::enabled));
}

}  // namespace

LogcatWidgetResult LogcatWidgetView::draw(
    const AppState& i_state, const ui::Look& i_look,
    LogcatWidgetMemory& o_memory, const mvu::Dispatch<AppMsg>& i_dispatch) {
  const mvu::Dispatch<FiltersMsg> filters = i_dispatch.child<ToFilters>();
  const mvu::Dispatch<StreamMsg> stream = i_dispatch.child<ToStream>();
  const mvu::Dispatch<LogMsg> log = i_dispatch.child<ToLog>();
  const mvu::Dispatch<FilesMsg> files = i_dispatch.child<ToFiles>();
  const mvu::Dispatch<BookmarksMsg> bookmarks = i_dispatch.child<ToBookmarks>();

  LogcatWidgetResult result;
  if (o_memory.painter != nullptr) {
    o_memory.painter->see(PaintViews::of(i_state.search, i_state.filters));
  }
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0F, 0.0F));
  ui::Toolbar::begin("logcat-bar", i_look);
  ui::Text::draw({.text = "Logcat", .kind = ui::TEXT_KIND_DIM}, i_look);
  ImGui::SameLine(0.0F, ui::SPACING_12);
  StreamControls::actionButton(i_state.stream, i_look, stream);
  // Before the quick filter, whose fields do not shrink past a point: in a
  // narrow widget they run past the right edge, and these stay in sight.
  ImGui::SameLine(0.0F, ui::SPACING_4);
  result.fullViewPressed = ui::Button::draw(
      {.id = "full-view", .icon = ui::ICON_MAXIMIZE_2, .tooltip = "Full view"},
      i_look);
  ImGui::SameLine(0.0F, ui::SPACING_4);
  const bool canFork = AppUpdate::canFork(i_state);
  if (ui::Button::draw(
          {.id = "new-window",
           .icon = ui::ICON_APP_WINDOW,
           .disabled = !canFork,
           .tooltip = canFork ? "New window: open this log in a new window, "
                                "which goes on streaming by itself"
                              : "New window: only a stream can open in a new "
                                "window"},
          i_look)) {
    i_dispatch.send(NewWindowPressed{});
  }
  if (const size_t on = filtersOn(i_state.filters); on > 0U) {
    ImGui::SameLine(0.0F, ui::SPACING_8);
    const std::string label =
        std::format("{} {}", on, on == 1U ? "filter" : "filters");
    result.filtersPressed =
        ui::Button::draw({.id = "filters",
                          .icon = ui::ICON_LIST_FILTER,
                          .label = label,
                          .kind = ui::BUTTON_KIND_PRIMARY,
                          .tooltip = "Open the filter list in the full view"},
                         i_look);
  }
  if (const std::string label = TimeText::label(i_state.time.applied.limits);
      !label.empty()) {
    ImGui::SameLine(0.0F, ui::SPACING_8);
    const std::string tooltip =
        std::format("{}. Change it in the full view",
                    TimeText::full(i_state.time.applied.limits));
    result.fullViewPressed = ui::Button::draw({.id = "time",
                                               .icon = ui::ICON_CLOCK,
                                               .label = label,
                                               .tooltip = tooltip},
                                              i_look) ||
                             result.fullViewPressed;
  }
  ui::Toolbar::divider(i_look);
  const float room = ImGui::GetContentRegionAvail().x - ui::SPACING_8;
  result.redrawAfter =
      QuickFilterBar::draw({i_state.filters, room, o_memory.suggester}, i_look,
                           o_memory.quick, o_memory.suggest, filters);
  ui::Toolbar::end();
  if (o_memory.suggester != nullptr &&
      !FieldDropDown::isSeen(o_memory.suggest)) {
    o_memory.suggester->see(std::nullopt);
  }

  const float height =
      std::max(1.0F, ImGui::GetContentRegionAvail().y - ui::STATUS_BAR_HEIGHT);
  ImGui::BeginChild("log", ImVec2(0.0F, height));
  result.animating = LogView::draw(
      {.log = i_state.log,
       .files = i_state.files,
       .filters = i_state.filters,
       .bookmarks = i_state.bookmarks,
       .stream = i_state.stream,
       .offersDevices = true,
       .offersLineActions = false,
       .offerFiles = false,
       .painter = o_memory.painter,
       .maxLines = i_state.maxLines.at(LOG_VIEW_KIND_WIDGET),
       .borders = i_state.tableBorders},
      i_look, o_memory.log, log, files, bookmarks, i_dispatch.child<ToTime>());
  ImGui::EndChild();
  result.animating =
      result.animating || FieldDropDown::isReturning(o_memory.suggest);
  StatusLine::draw(i_state, {.devices = true, .files = false}, i_look);
  ImGui::PopStyleVar();
  return result;
}

}  // namespace iv::logcat
