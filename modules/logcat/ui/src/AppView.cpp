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
constexpr float NARROWEST_DETAIL = 240.0F;
constexpr float NARROWEST_RESULTS = 240.0F;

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
};

constexpr std::array<std::string_view, SIDE_TAB_MAX> SIDE_TABS = {
    "File Explorer", "Filter & Bookmark"};

// The filters, taking the height there is, and the bookmarks under them.
void filterTab(const AppState& i_state, const ui::Look& i_look,
               AppViewMemory& o_memory, const Features& i_features) {
  const float bookmarks = BookmarkPanel::height();
  const float filters =
      std::max(LOWEST_LOG, ImGui::GetContentRegionAvail().y - bookmarks);
  ImGui::BeginChild("filters", ImVec2(0.0F, filters));
  FilterPanel::draw(i_state.filters, i_look, o_memory.filters,
                    o_memory.filterDialog, i_features.filters);
  ImGui::EndChild();
  ImGui::BeginChild("bookmarks", ImVec2(0.0F, 0.0F));
  BookmarkPanel::draw(i_state.bookmarks, i_look, i_features.bookmarks);
  ImGui::EndChild();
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

void sidePanel(const AppState& i_state, const ui::Look& i_look,
               AppViewMemory& o_memory, const Features& i_features) {
  ui::SidePanel::begin({.id = "side", .width = o_memory.sideWidth}, i_look);
  const auto tab = static_cast<uint32_t>(o_memory.sideTab);
  if (const std::optional<uint32_t> clicked = ui::TabBar::draw(
          {.id = "side-tabs", .labels = SIDE_TABS, .chosen = tab}, i_look)) {
    o_memory.sideTab = static_cast<SideTab>(*clicked);
  }
  if (o_memory.sideTab == SIDE_TAB_EXPLORER) {
    explorerTab(i_state, i_look, i_features);
  } else {
    filterTab(i_state, i_look, o_memory, i_features);
  }
  ui::SidePanel::end();
}

// The search results and the selected line, side by side. Whether a table
// needs another frame.
bool bottom(const AppState& i_state, const ui::Look& i_look,
            AppViewMemory& o_memory, const Features& i_features) {
  const float width = ImGui::GetContentRegionAvail().x;
  const float widest = std::max(NARROWEST_DETAIL, width - NARROWEST_RESULTS);
  const float detail =
      std::clamp(o_memory.detailWidth, NARROWEST_DETAIL, widest);
  ImGui::BeginChild("search",
                    ImVec2(std::max(1.0F, width - detail - SPLITTER), 0.0F));
  const bool animating = SearchPanel::draw(
      {i_state.search, i_state.filters, i_state.bookmarks}, i_look,
      o_memory.results, i_features.search, i_features.bookmarks);
  ImGui::EndChild();
  ImGui::SameLine(0.0F, 0.0F);
  o_memory.detailWidth = ui::Splitter::draw({.id = "detail-edge",
                                             .size = detail,
                                             .smallest = NARROWEST_DETAIL,
                                             .largest = widest,
                                             .sizesNext = true},
                                            i_look, o_memory.detailSplitter)
                             .value_or(o_memory.detailWidth);
  ImGui::SameLine(0.0F, 0.0F);
  ui::SidePanel::begin({.id = "detail", .width = 0.0F}, i_look);
  // A stream is one file.
  const std::span<const ports::FileRef> shown =
      StreamUpdate::isShown(i_state.stream)
          ? std::span<const ports::FileRef>(&i_state.stream.file, 1U)
          : std::span<const ports::FileRef>(i_state.files.open);
  DetailPanel::draw(i_state.log, shown, i_look);
  ui::SidePanel::end();
  return animating;
}

// The log above, the search results and the selected line below.
bool mainArea(const AppState& i_state, const ui::Look& i_look,
              AppViewMemory& o_memory, const Features& i_features) {
  const float height = ImGui::GetContentRegionAvail().y;
  const float highest = std::max(LOWEST_BOTTOM, height - LOWEST_LOG);
  const float lower = std::clamp(o_memory.bottomHeight, LOWEST_BOTTOM, highest);
  ImGui::BeginChild("log",
                    ImVec2(0.0F, std::max(1.0F, height - lower - SPLITTER)));
  bool animating = LogView::draw(
      {i_state.log, i_state.files, i_state.filters, i_state.bookmarks,
       i_state.stream, o_memory.offers.devices != DEVICE_CONTROLS_NONE},
      i_look, o_memory.log, i_features.log, i_features.files,
      i_features.bookmarks);
  ImGui::EndChild();
  o_memory.bottomHeight = ui::Splitter::draw({.id = "bottom-edge",
                                              .kind = ui::SPLITTER_KIND_STACKED,
                                              .size = lower,
                                              .smallest = LOWEST_BOTTOM,
                                              .largest = highest,
                                              .sizesNext = true},
                                             i_look, o_memory.bottomSplitter)
                              .value_or(o_memory.bottomHeight);
  ImGui::BeginChild("bottom", ImVec2(0.0F, 0.0F));
  animating = bottom(i_state, i_look, o_memory, i_features) || animating;
  ImGui::EndChild();
  return animating;
}

}  // namespace

AppViewResult AppView::draw(const AppState& i_state, const ui::Look& i_look,
                            AppViewMemory& o_memory,
                            const mvu::Dispatch<AppMsg>& i_dispatch) {
  const ImGuiViewport& viewport = *ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(viewport.WorkPos);
  ImGui::SetNextWindowSize(viewport.WorkSize);
  const auto flags = static_cast<ImGuiWindowFlags>(
      static_cast<uint32_t>(ImGuiWindowFlags_NoDecoration) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoMove) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoSavedSettings) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoBringToFrontOnFocus));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0F);
  ImGui::Begin("viewer", nullptr, flags);
  ImGui::PopStyleVar(2);
  const AppViewResult result = fill(i_state, i_look, o_memory, i_dispatch);
  ImGui::End();
  return result;
}

AppViewResult AppView::fill(const AppState& i_state, const ui::Look& i_look,
                            AppViewMemory& o_memory,
                            const mvu::Dispatch<AppMsg>& i_dispatch) {
  const Features features{
      i_dispatch.child<ToBookmarks>(), i_dispatch.child<ToExplorer>(),
      i_dispatch.child<ToFiles>(),     i_dispatch.child<ToFilters>(),
      i_dispatch.child<ToLog>(),       i_dispatch.child<ToSave>(),
      i_dispatch.child<ToSearch>(),    i_dispatch.child<ToStream>()};
  // The panels meet without gaps.
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0F, 0.0F));

  AppViewResult result;
  const AppViewOffers& offers = o_memory.offers;
  result.redrawAfter =
      TopBar::draw({.filters = i_state.filters,
                    .search = i_state.search,
                    .stream = i_state.stream,
                    .save = i_state.save,
                    .following = i_state.log.rows.scroll.following,
                    .devices = offers.devices,
                    .themeChoice = offers.themeChoice,
                    .newWindow = offers.newWindow,
                    .canFork = AppUpdate::canFork(i_state)},
                   i_look, o_memory.top,
                   {features.files, features.filters, features.save,
                    features.search, features.stream, i_dispatch});

  const float body =
      std::max(1.0F, ImGui::GetContentRegionAvail().y - ui::STATUS_BAR_HEIGHT);
  ImGui::BeginChild("body", ImVec2(0.0F, body));
  sidePanel(i_state, i_look, o_memory, features);
  ImGui::SameLine(0.0F, 0.0F);
  o_memory.sideWidth = ui::Splitter::draw({.id = "side-edge",
                                           .size = o_memory.sideWidth,
                                           .smallest = NARROWEST_SIDE,
                                           .largest = WIDEST_SIDE},
                                          i_look, o_memory.sideSplitter)
                           .value_or(o_memory.sideWidth);
  ImGui::SameLine(0.0F, 0.0F);
  ImGui::BeginChild("main", ImVec2(0.0F, 0.0F));
  result.animating = mainArea(i_state, i_look, o_memory, features);
  ImGui::EndChild();
  ImGui::EndChild();

  StatusLine::draw(i_state, {.devices = offers.devices != DEVICE_CONTROLS_NONE},
                   i_look);
  FilesPanel::drawOrdering(i_state.files, i_look, features.files);
  ExplorerPanel::drawDialogs(i_state.explorer, i_look, features.explorer);
  FilterDialog::draw(i_look, o_memory.filterDialog, features.filters);
  if (const std::optional<double> later =
          CacheCheckDialog::draw(i_state.files, i_look, o_memory.cacheCheck)) {
    result.redrawAfter = std::min(result.redrawAfter.value_or(*later), *later);
  }
  ImGui::PopStyleVar();
  return result;
}

}  // namespace iv::logcat
