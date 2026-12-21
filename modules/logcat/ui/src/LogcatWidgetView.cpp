#include "iv/logcat/ui/LogcatWidgetView.h"

#include <imgui.h>

#include <algorithm>

#include "iv/logcat/ui/LogView.h"
#include "iv/logcat/ui/StatusLine.h"
#include "iv/logcat/ui/StreamControls.h"
#include "iv/ui/Text.h"
#include "iv/ui/Toolbar.h"

namespace iv::logcat {

LogcatWidgetResult LogcatWidgetView::draw(
    const AppState& i_state, const ui::Look& i_look,
    LogcatWidgetMemory& o_memory, const mvu::Dispatch<AppMsg>& i_dispatch) {
  const mvu::Dispatch<FiltersMsg> filters = i_dispatch.child<ToFilters>();
  const mvu::Dispatch<StreamMsg> stream = i_dispatch.child<ToStream>();
  const mvu::Dispatch<LogMsg> log = i_dispatch.child<ToLog>();
  const mvu::Dispatch<FilesMsg> files = i_dispatch.child<ToFiles>();
  const mvu::Dispatch<BookmarksMsg> bookmarks = i_dispatch.child<ToBookmarks>();

  LogcatWidgetResult result;
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0F, 0.0F));
  ui::Toolbar::begin("logcat-bar", i_look);
  ui::Text::draw({.text = "Logcat", .kind = ui::TEXT_KIND_DIM}, i_look);
  ImGui::SameLine(0.0F, ui::SPACING_12);
  StreamControls::actionButton(i_state.stream, i_look, stream);
  ui::Toolbar::divider(i_look);
  const float room = ImGui::GetContentRegionAvail().x - ui::SPACING_8;
  result.redrawAfter =
      QuickFilterBar::draw({i_state.filters, room}, i_look, o_memory.quick,
                           o_memory.suggest, filters);
  ui::Toolbar::end();

  const float height =
      std::max(1.0F, ImGui::GetContentRegionAvail().y - ui::STATUS_BAR_HEIGHT);
  ImGui::BeginChild("log", ImVec2(0.0F, height));
  result.animating = LogView::draw({.log = i_state.log,
                                    .files = i_state.files,
                                    .filters = i_state.filters,
                                    .bookmarks = i_state.bookmarks,
                                    .stream = i_state.stream,
                                    .offersDevices = true,
                                    .offerBookmark = false,
                                    .offerFiles = false},
                                   i_look, o_memory.log, log, files, bookmarks);
  ImGui::EndChild();
  StatusLine::draw(i_state, {.devices = true, .files = false}, i_look);
  ImGui::PopStyleVar();
  return result;
}

}  // namespace iv::logcat
