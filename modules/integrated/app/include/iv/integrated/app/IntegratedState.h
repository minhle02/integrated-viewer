#pragma once

#include <array>
#include <bitset>
#include <cstdint>
#include <optional>
#include <string_view>

namespace iv::integrated {

// The widgets of the window, in the order of the apps' links to the menu bar.
enum Widget : uint8_t {
  WIDGET_SCRCPY = 0,
  WIDGET_TERMINAL,
  WIDGET_LOGCAT,
  WIDGET_SCRCPY_2,  // the second mirror
  WIDGET_MAX,
};
using WidgetSet = std::bitset<WIDGET_MAX>;

// The pages of the window, in the order of the rail. The shell knows them by
// number only: the app says what each draws.
enum Page : uint8_t {
  PAGE_INTEGRATED = 0,  // the widgets of the layout
  PAGE_LOGCAT,          // the full logcat viewer
  PAGE_MAX,
};

// The layouts of the Integrated page, in the order of the View panel.
enum Layout : uint8_t {
  LAYOUT_MIRROR_TERMINAL_LOGCAT = 0,
  LAYOUT_TWO_MIRRORS_TERMINAL,
  LAYOUT_MAX,
};

// One widget across the top, and two side by side under it.
struct LayoutGrid {
  Widget top = WIDGET_SCRCPY;
  Widget lowerLeft = WIDGET_TERMINAL;
  Widget lowerRight = WIDGET_LOGCAT;
  std::string_view name = {};  // as the View panel shows it
  std::string_view key = {};   // as the settings keep it
};

inline constexpr std::array<LayoutGrid, LAYOUT_MAX> LAYOUTS = {{
    {.top = WIDGET_SCRCPY,
     .lowerLeft = WIDGET_TERMINAL,
     .lowerRight = WIDGET_LOGCAT,
     .name = "Mirror, terminal, logcat",
     .key = "mirror-terminal-logcat"},
    {.top = WIDGET_SCRCPY,
     .lowerLeft = WIDGET_TERMINAL,
     .lowerRight = WIDGET_SCRCPY_2,
     .name = "Two mirrors, terminal",
     .key = "two-mirrors-terminal"},
}};

// What the shell shows: the page and the layout. The menu bar has a state of
// its own.
struct IntegratedState {
  Page page = PAGE_INTEGRATED;
  Layout layout = LAYOUT_MIRROR_TERMINAL_LOGCAT;
  // A layout that the user picked, which would stop a widget: the dialog asks
  // about it.
  std::optional<Layout> pending = std::nullopt;
  // The widgets that start or run, as the app last told it.
  WidgetSet active = {};
};

}  // namespace iv::integrated
