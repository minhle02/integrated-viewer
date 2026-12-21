#pragma once

#include <cstdint>
#include <optional>

#include "iv/logcat/app/AppMsg.h"
#include "iv/logcat/app/AppState.h"
#include "iv/logcat/ui/CacheCheckDialog.h"
#include "iv/logcat/ui/FilterDialog.h"
#include "iv/logcat/ui/FilterPanel.h"
#include "iv/logcat/ui/RowTable.h"
#include "iv/logcat/ui/StreamControls.h"
#include "iv/logcat/ui/TopBar.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"
#include "iv/ui/Splitter.h"

namespace iv::logcat {

// The tabs of the side panel, in the order they are drawn.
enum SideTab : uint8_t {
  SIDE_TAB_EXPLORER = 0,
  SIDE_TAB_FILTERS,
  SIDE_TAB_MAX,
};

// What the app around the view lets it show.
struct AppViewOffers {
  DeviceControls devices = DEVICE_CONTROLS_NONE;
  // Without it the window follows the theme of the system.
  bool themeChoice = true;
  // New window, which needs DEVICE_CONTROLS_NO_CHOOSER.
  bool newWindow = false;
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
  ui::SplitterMemory detailSplitter;
  SideTab sideTab = SIDE_TAB_FILTERS;
  float sideWidth = 264.0F;
  float bottomHeight = 248.0F;
  float detailWidth = 440.0F;
  AppViewOffers offers;
};

// What the loop must do after a frame.
struct AppViewResult {
  // Something is moving by itself: draw again at once.
  bool animating = false;
  // Draw again after this many seconds even if nothing happens.
  std::optional<double> redrawAfter;
};

// The whole logcat viewer.
class AppView {
 public:
  // Over the whole window.
  static AppViewResult draw(const AppState& i_state, const ui::Look& i_look,
                            AppViewMemory& o_memory,
                            const mvu::Dispatch<AppMsg>& i_dispatch);
  // In the current Dear ImGui area, such as a page of a larger window.
  static AppViewResult fill(const AppState& i_state, const ui::Look& i_look,
                            AppViewMemory& o_memory,
                            const mvu::Dispatch<AppMsg>& i_dispatch);
};

}  // namespace iv::logcat
