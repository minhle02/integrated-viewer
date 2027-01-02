#include "iv/logcat/ui/AppView.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string_view>

#include "iv/logcat/app/AppUpdate.h"
#include "iv/logcat/app/files/ShownFiles.h"
#include "iv/logcat/app/search/SearchUpdate.h"
#include "iv/logcat/app/stream/StreamUpdate.h"
#include "iv/logcat/ui/BookmarkPanel.h"
#include "iv/logcat/ui/DetailPanel.h"
#include "iv/logcat/ui/ExplorerPanel.h"
#include "iv/logcat/ui/FilesPanel.h"
#include "iv/logcat/ui/LogView.h"
#include "iv/logcat/ui/SearchPanel.h"
#include "iv/logcat/ui/StatusLine.h"
#include "iv/logcat/ui/StreamPanel.h"
#include "iv/ui/SidePanel.h"
#include "iv/ui/TabBar.h"

namespace iv::logcat {
namespace {

constexpr float SPLITTER = 4.0F;
constexpr float NARROWEST_SIDE = 220.0F;
constexpr float WIDEST_SIDE = 480.0F;
constexpr float LOWEST_LOG = 120.0F;
constexpr float LOWEST_TREE = 120.0F;
constexpr float LOWEST_BOTTOM = 96.0F;
// Of the selected line, and of the tab above it in the side panel.
constexpr float LOWEST_DETAIL = 120.0F;
constexpr float LOWEST_TAB = 160.0F;

// The dispatchers of the features, made once a frame.
struct Features {
  mvu::Dispatch<BookmarksMsg> bookmarks;
  mvu::Dispatch<ExplorerMsg> explorer;
  mvu::Dispatch<FilesMsg> files;
  mvu::Dispatch<FiltersMsg> filters;
  mvu::Dispatch<LogMsg> log;
  mvu::Dispatch<SaveMsg> save;
  mvu::Dispatch<SearchMsg> search;
  mvu::Dispatch<StreamMsg> stream;
  mvu::Dispatch<TimeMsg> time;
};

// The lines of the log read so far, before any filter.
uint64_t linesOf(const AppState& i_state) {
  if (StreamUpdate::isShown(i_state.stream)) {
    return i_state.stream.lineCount;
  }
  return i_state.files.progress ? i_state.files.progress->lineCount : 0U;
}

// The filters, taking the height there is, and the bookmarks under them.
std::optional<FilterTransfer> filterTab(const AppState& i_state,
                                        const ui::Look& i_look,
                                        AppViewMemory& o_memory,
                                        const Features& i_features) {
  const float bookmarks = BookmarkPanel::height();
  const float filters =
      std::max(LOWEST_LOG, ImGui::GetContentRegionAvail().y - bookmarks);
  ImGui::BeginChild("filters", ImVec2(0.0F, filters));
  const std::optional<FilterTransfer> transfer = FilterPanel::draw(
      i_state.filters, i_look, o_memory.offers.transfers, o_memory.filters,
      o_memory.filterDialog, i_features.filters);
  ImGui::EndChild();
  ImGui::BeginChild("bookmarks", ImVec2(0.0F, 0.0F));
  BookmarkPanel::draw(i_state.bookmarks, i_look, i_features.bookmarks);
  ImGui::EndChild();
  return transfer;
}

// The tree of folders, taking the height there is, and under it what is open,
// or the stream.
void explorerTab(const AppState& i_state, const ui::Look& i_look,
                 const Features& i_features) {
  const bool streamed = StreamUpdate::isShown(i_state.stream);
  const float below =
      streamed ? StreamPanel::height() : FilesPanel::height(i_state.files);
  const float tree =
      std::max(LOWEST_TREE, ImGui::GetContentRegionAvail().y - below);
  ImGui::BeginChild("tree", ImVec2(0.0F, tree));
  ExplorerPanel::draw(i_state.explorer, i_state.save, i_look,
                      i_features.explorer);
  ImGui::EndChild();
  ImGui::BeginChild("files", ImVec2(0.0F, 0.0F));
  if (streamed) {
    StreamPanel::draw(i_state.stream, i_look);
  } else {
    FilesPanel::draw(i_state.files, i_look, i_features.files);
  }
  ImGui::EndChild();
}

// The tabs, the content of the tab chosen, and under it the selected line,
// which stays when the tab changes.
std::optional<FilterTransfer> sidePanel(const AppState& i_state,
                                        const ui::Look& i_look,
                                        AppViewMemory& o_memory,
                                        const Features& i_features) {
  std::optional<FilterTransfer> transfer;
  ui::SidePanel::begin({.id = "side", .width = o_memory.sideWidth}, i_look);
  SideTabExtra* const extra = o_memory.sideTabExtra;
  const bool offered = extra != nullptr && extra->isOffered();
  if (!offered && o_memory.sideTab == SIDE_TAB_EXTRA) {
    o_memory.sideTab = SIDE_TAB_FILTERS;
  }
  const std::array<std::string_view, SIDE_TAB_MAX> names = {
      "Files", "Filters", offered ? extra->label() : std::string_view()};
  const std::span<const std::string_view> labels =
      std::span(names).first(offered ? SIDE_TAB_MAX : SIDE_TAB_EXTRA);
  const auto tab = static_cast<uint32_t>(o_memory.sideTab);
  if (const std::optional<uint32_t> clicked = ui::TabBar::draw(
          {.id = "side-tabs", .labels = labels, .chosen = tab}, i_look)) {
    o_memory.sideTab = static_cast<SideTab>(*clicked);
  }
  const float height = ImGui::GetContentRegionAvail().y;
  const float highest = std::max(LOWEST_DETAIL, height - LOWEST_TAB - SPLITTER);
  const float detail =
      std::clamp(o_memory.detailHeight, LOWEST_DETAIL, highest);
  ImGui::BeginChild("tab",
                    ImVec2(0.0F, std::max(1.0F, height - detail - SPLITTER)));
  if (o_memory.sideTab == SIDE_TAB_EXPLORER) {
    explorerTab(i_state, i_look, i_features);
  } else if (o_memory.sideTab == SIDE_TAB_EXTRA) {
    extra->draw(i_look);
  } else {
    transfer = filterTab(i_state, i_look, o_memory, i_features);
  }
  ImGui::EndChild();
  o_memory.detailHeight = ui::Splitter::draw({.id = "detail-edge",
                                              .kind = ui::SPLITTER_KIND_STACKED,
                                              .size = detail,
                                              .smallest = LOWEST_DETAIL,
                                              .largest = highest,
                                              .sizesNext = true},
                                             i_look, o_memory.detailSplitter)
                              .value_or(o_memory.detailHeight);
  ui::SidePanel::begin({.id = "detail", .width = 0.0F}, i_look);
  DetailPanel::draw(i_state.log, ShownFiles::of(i_state.stream, i_state.files),
                    i_look);
  ui::SidePanel::end();
  ui::SidePanel::end();
  return transfer;
}

// The log, and under it the search results with all the width, only while
// there is a search. Whether a table needs another frame. o_log is where the
// log is.
bool mainArea(const AppState& i_state, const ui::Look& i_look,
              AppViewMemory& o_memory, const Features& i_features,
              DropZone& o_log) {
  const uint32_t maxLines = i_state.maxLines.at(LOG_VIEW_KIND_PAGE);
  const float height = ImGui::GetContentRegionAvail().y;
  const bool searched = SearchUpdate::isShown(i_state.search);
  const float highest = std::max(LOWEST_BOTTOM, height - LOWEST_LOG);
  const float lower = std::clamp(o_memory.bottomHeight, LOWEST_BOTTOM, highest);
  const float log = searched ? height - lower - SPLITTER : height;
  ImGui::BeginChild("log", ImVec2(0.0F, std::max(1.0F, log)));
  bool animating = LogView::draw(
      {i_state.log, i_state.files, i_state.filters, i_state.bookmarks,
       i_state.stream, o_memory.offers.devices, true, true, o_memory.painter,
       maxLines, i_state.tableBorders},
      i_look, o_memory.log, i_features.log, i_features.files,
      i_features.bookmarks, i_features.time);
  ImGui::EndChild();
  const ImVec2 topLeft = ImGui::GetItemRectMin();
  const ImVec2 bottomRight = ImGui::GetItemRectMax();
  o_log = {topLeft.x, topLeft.y, bottomRight.x, bottomRight.y};
  if (!searched) {
    return animating;
  }
  o_memory.bottomHeight = ui::Splitter::draw({.id = "bottom-edge",
                                              .kind = ui::SPLITTER_KIND_STACKED,
                                              .size = lower,
                                              .smallest = LOWEST_BOTTOM,
                                              .largest = highest,
                                              .sizesNext = true},
                                             i_look, o_memory.bottomSplitter)
                              .value_or(o_memory.bottomHeight);
  ImGui::BeginChild("search", ImVec2(0.0F, 0.0F));
  animating =
      SearchPanel::draw({i_state.search, i_state.filters, i_state.bookmarks,
                         o_memory.painter, maxLines, i_state.tableBorders},
                        i_look, o_memory.results, i_features.search,
                        i_features.bookmarks, i_features.time) ||
      animating;
  ImGui::EndChild();
  return animating;
}

}  // namespace

AppViewResult AppView::fill(const AppState& i_state, const ui::Look& i_look,
                            AppViewMemory& o_memory,
                            const mvu::Dispatch<AppMsg>& i_dispatch) {
  const Features features{
      i_dispatch.child<ToBookmarks>(), i_dispatch.child<ToExplorer>(),
      i_dispatch.child<ToFiles>(),     i_dispatch.child<ToFilters>(),
      i_dispatch.child<ToLog>(),       i_dispatch.child<ToSave>(),
      i_dispatch.child<ToSearch>(),    i_dispatch.child<ToStream>(),
      i_dispatch.child<ToTime>()};
  // The panels meet without gaps.
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0F, 0.0F));

  AppViewResult result;
  const AppViewOffers& offers = o_memory.offers;
  if (o_memory.painter != nullptr) {
    o_memory.painter->see(PaintViews::of(i_state.search, i_state.filters));
  }
  result.redrawAfter = TopBar::draw(
      {.filters = i_state.filters,
       .search = i_state.search,
       .stream = i_state.stream,
       .save = i_state.save,
       .source = i_state.source,
       .files = i_state.files,
       .time = i_state.time,
       .lineCount = linesOf(i_state),
       .isLogEmpty = i_state.log.rows.rowCount == 0U && !i_state.log.building,
       .following = i_state.log.rows.scroll.following,
       .devices = offers.devices,
       .newWindow = offers.newWindow,
       .canFork = AppUpdate::canFork(i_state),
       .suggester = o_memory.suggester},
      i_look, o_memory.top,
      {features.files, features.filters, features.save, features.search,
       features.stream, features.time, i_dispatch});

  const float body =
      std::max(1.0F, ImGui::GetContentRegionAvail().y - ui::STATUS_BAR_HEIGHT);
  ImGui::BeginChild("body", ImVec2(0.0F, body));
  result.transfer = sidePanel(i_state, i_look, o_memory, features);
  ImGui::SameLine(0.0F, 0.0F);
  o_memory.sideWidth = ui::Splitter::draw({.id = "side-edge",
                                           .size = o_memory.sideWidth,
                                           .smallest = NARROWEST_SIDE,
                                           .largest = WIDEST_SIDE},
                                          i_look, o_memory.sideSplitter)
                           .value_or(o_memory.sideWidth);
  ImGui::SameLine(0.0F, 0.0F);
  ImGui::BeginChild("main", ImVec2(0.0F, 0.0F));
  DropZone log;
  result.animating = mainArea(i_state, i_look, o_memory, features, log);
  if (AppUpdate::canDrop(i_state)) {
    result.dropZone = log;
  }
  ImGui::EndChild();
  ImGui::EndChild();

  StatusLine::draw(i_state, {.devices = offers.devices}, i_look);
  FilesPanel::drawOrdering(i_state.files, i_look, features.files);
  ExplorerPanel::drawDialogs(i_state.explorer, i_look, features.explorer);
  FilterDialog::draw(i_state.filters.sets, i_look, o_memory.suggester,
                     o_memory.filterDialog, features.filters);
  // The dialog keeps its last field when it closes.
  const bool inDialog = o_memory.filterDialog.open;
  const SuggestMemory& suggest =
      inDialog ? o_memory.filterDialog.suggest : o_memory.top.suggest;
  if (o_memory.suggester != nullptr && !FieldDropDown::isSeen(suggest)) {
    o_memory.suggester->see(std::nullopt);
  }
  result.animating = result.animating || FieldDropDown::isReturning(suggest);
  if (const std::optional<double> later =
          CacheCheckDialog::draw(i_state.files, i_look, o_memory.cacheCheck)) {
    result.redrawAfter = std::min(result.redrawAfter.value_or(*later), *later);
  }
  ImGui::PopStyleVar();
  return result;
}

}  // namespace iv::logcat
