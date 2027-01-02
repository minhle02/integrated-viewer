#pragma once

#include <cstdint>
#include <optional>

#include "iv/logcat/app/AppMsg.h"
#include "iv/logcat/app/AppState.h"
#include "iv/logcat/ui/CacheCheckDialog.h"
#include "iv/logcat/ui/DropZone.h"
#include "iv/logcat/ui/FilterDialog.h"
#include "iv/logcat/ui/FilterPanel.h"
#include "iv/logcat/ui/LogPainter.h"
#include "iv/logcat/ui/RowTable.h"
#include "iv/logcat/ui/SideTabExtra.h"
#include "iv/logcat/ui/TopBar.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"
#include "iv/ui/Splitter.h"

namespace iv::logcat {

// The tabs of the side panel, in the order they are drawn.
enum SideTab : uint8_t {
  SIDE_TAB_EXPLORER = 0,
  SIDE_TAB_FILTERS,
  SIDE_TAB_EXTRA,  // only while the window offers one
  SIDE_TAB_MAX,
};

// What the app around the view lets it show. The menu bar of the app
// chooses the device, and has the theme.
struct AppViewOffers {
  // Start, Stop or Retry, and pause: the app can reach devices.
  bool devices = false;
  // New window, under them: the app can open a window of itself.
  bool newWindow = false;
  // Import and export of filter sets: the app has the windows for them.
  bool transfers = false;
};

// All that the views keep from frame to frame. None of it is app state.
struct AppViewMemory {
  TopBarMemory top;
  FilterPanelMemory filters;
  FilterDialogMemory filterDialog;
  CacheCheckMemory cacheCheck;
  RowTableMemory log;
  RowTableMemory results;
  ui::SplitterMemory sideSplitter;
  ui::SplitterMemory bottomSplitter;
  ui::SplitterMemory detailSplitter;  // above the selected line
  SideTab sideTab = SIDE_TAB_FILTERS;
  float sideWidth = 264.0F;
  float bottomHeight = 248.0F;  // of the search results
  float detailHeight = 260.0F;  // of the selected line, in the side panel
  AppViewOffers offers;
  // Who paints rows and the query, or null. It must outlive the view.
  LogPainter* painter = nullptr;
  // Who suggests values for the quick filter and in the filter dialog, or null.
  // It must outlive the view.
  FieldSuggester* suggester = nullptr;
  // Who fills one more tab of the side panel, or null. It must outlive the
  // view.
  SideTabExtra* sideTabExtra = nullptr;
};

// What the loop must do after a frame.
struct AppViewResult {
  // Something is moving by itself: draw again at once.
  bool animating = false;
  // Draw again after this many seconds even if nothing happens.
  std::optional<double> redrawAfter;
  // The user asked for an import or an export.
  std::optional<FilterTransfer> transfer;
  // The table of the log, while files and folders may be dropped on it.
  std::optional<DropZone> dropZone;
};

// The whole logcat viewer, one form for every app.
class AppView {
 public:
  // In the current Dear ImGui area, under the menu bar of the app.
  static AppViewResult fill(const AppState& i_state, const ui::Look& i_look,
                            AppViewMemory& o_memory,
                            const mvu::Dispatch<AppMsg>& i_dispatch);
};

}  // namespace iv::logcat
