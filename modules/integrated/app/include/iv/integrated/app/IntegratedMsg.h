#pragma once

#include <variant>
#include <vector>

#include "iv/integrated/app/IntegratedState.h"

namespace iv::integrated {

// From the rail, its keys, or a widget that asks for a page.
// PAGE_PLUGIN does nothing: PluginPagePicked names the page.
struct PagePicked {
  Page page = PAGE_INTEGRATED;
};

// From the rail: a page of a plugin.
struct PluginPagePicked {
  PluginPageRef page;
};

// From the app, when the plugins changed: the pages that they have now. If the
// page shown is gone, the first page of the rail shows.
struct PluginPagesChanged {
  std::vector<PluginPageRef> pages;
};

// From the View panel of the Integrated page.
struct LayoutPicked {
  Layout layout = LAYOUT_MIRROR_TERMINAL_LOGCAT;
};

// Yes in the dialog of the layout: stop the widgets, and change the layout.
struct LayoutConfirmed {};

// No, Escape, or a click outside the dialog of the layout.
struct LayoutCancelled {};

// From the View panel of the Integrated page: where a mirror puts its picture.
struct AlignPicked {
  Mirror mirror = MIRROR_FIRST;
  PictureAlign align = PICTURE_ALIGN_CENTER;
};

// From the app, when the set of the widgets that start or run changes.
struct WidgetsActive {
  WidgetSet active = {};
};

using IntegratedMsg =
    std::variant<PagePicked, PluginPagePicked, PluginPagesChanged, LayoutPicked,
                 LayoutConfirmed, LayoutCancelled, AlignPicked, WidgetsActive>;

}  // namespace iv::integrated
