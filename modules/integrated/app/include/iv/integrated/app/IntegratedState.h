#pragma once

#include <array>
#include <bitset>
#include <cstdint>
#include <optional>
#include <string>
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
  PAGE_SETTINGS,        // the options of the app and of the plugins
  PAGE_PLUGIN,          // a rail page of a plugin: IntegratedState::pluginPage
  PAGE_MAX,
};

// A rail page of a plugin: the plugin's name, and the id of the page.
struct PluginPageRef {
  std::string plugin;
  std::string id;

  bool operator==(const PluginPageRef&) const = default;
};

// The layouts of the Integrated page, in the order of the View panel.
enum Layout : uint8_t {
  LAYOUT_MIRROR_TERMINAL_LOGCAT = 0,
  LAYOUT_TWO_MIRRORS_TERMINAL,
  LAYOUT_TWO_MIRRORS,
  LAYOUT_TWO_MIRRORS_LOGCAT,
  LAYOUT_MAX,
};

// One widget across the top. Under it, two side by side, or the lower left
// one with all the width when there is no lower right one.
struct LayoutGrid {
  Widget top = WIDGET_SCRCPY;
  Widget lowerLeft = WIDGET_TERMINAL;
  std::optional<Widget> lowerRight = WIDGET_LOGCAT;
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
    {.top = WIDGET_SCRCPY,
     .lowerLeft = WIDGET_SCRCPY_2,
     .lowerRight = std::nullopt,
     .name = "Two mirrors",
     .key = "two-mirrors"},
    {.top = WIDGET_SCRCPY,
     .lowerLeft = WIDGET_SCRCPY_2,
     .lowerRight = WIDGET_LOGCAT,
     .name = "Two mirrors, logcat",
     .key = "two-mirrors-logcat"},
}};

// The mirrors of the Integrated page, and the widget of each.
enum Mirror : uint8_t {
  MIRROR_FIRST = 0,  // at the top, in each layout
  MIRROR_SECOND,     // under the first, in the layouts with two mirrors
  MIRROR_MAX,
};

inline constexpr std::array<Widget, MIRROR_MAX> MIRROR_WIDGETS = {
    WIDGET_SCRCPY, WIDGET_SCRCPY_2};

// Where the picture of a mirror goes across its area. Up and down, it is
// always in the middle.
enum PictureAlign : uint8_t {
  PICTURE_ALIGN_LEFT = 0,
  PICTURE_ALIGN_CENTER,
  PICTURE_ALIGN_RIGHT,
  PICTURE_ALIGN_MAX,
};

struct AlignChoice {
  std::string_view name = {};  // as the View panel shows it
  std::string_view key = {};   // as the settings keep it
};

inline constexpr std::array<AlignChoice, PICTURE_ALIGN_MAX> ALIGNS = {{
    {.name = "Left", .key = "left"},
    {.name = "Center", .key = "center"},
    {.name = "Right", .key = "right"},
}};

using MirrorAligns = std::array<PictureAlign, MIRROR_MAX>;

// What the shell shows: the page, the layout, and where each mirror puts its
// picture. The menu bar has a state of its own.
struct IntegratedState {
  Page page = PAGE_INTEGRATED;
  // The first page of the rail. An app without the Integrated page has
  // PAGE_LOGCAT here: it shows no item and takes no key for the pages before.
  Page home = PAGE_INTEGRATED;
  // The page of a plugin that shows while page is PAGE_PLUGIN.
  PluginPageRef pluginPage;
  Layout layout = LAYOUT_MIRROR_TERMINAL_LOGCAT;
  // A layout that the user picked, which would stop a widget: the dialog asks
  // about it.
  std::optional<Layout> pending = std::nullopt;
  // The widgets that start or run, as the app last told it.
  WidgetSet active = {};
  // The alignment of each mirror, also of one that the layout does not show.
  MirrorAligns aligns = {PICTURE_ALIGN_CENTER, PICTURE_ALIGN_CENTER};
};

}  // namespace iv::integrated
