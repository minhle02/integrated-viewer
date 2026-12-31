#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <span>

#include "iv/integrated/app/IntegratedMsg.h"
#include "iv/integrated/app/IntegratedState.h"
#include "iv/integrated/ui/Rail.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::integrated {

// What the app draws in the shell. Each fills the current Dear ImGui child
// area, which the view has opened for it.
struct Pages {
  // The menu bar, across the top, above the page shown, which it gets.
  std::function<void(Page)> bar;
  // A strip under the menu bar, over every page. Empty: none.
  std::function<void()> banner{};
  std::function<void()> integrated;
  std::function<void()> logcat;
  std::function<void()> settings;
  // The page of a plugin, while PAGE_PLUGIN shows.
  std::function<void(const PluginPageRef&)> plugin;
};

// The whole window: the rail at the left, with the pages of the plugins and
// the app's buttons under its pages; at its right the menu bar, and under it
// the page shown. The app draws its dialogs after it. Ctrl+1 and Ctrl+2 (⌘1 and
// ⌘2 on macOS) pick the pages, and Ctrl+, (⌘, on macOS) the settings page,
// unless a dialog is open.
class ShellView {
 public:
  // The index in i_buttons of the button of the rail that was pressed in this
  // frame, if one was. The view does nothing else with a press.
  static std::optional<size_t> draw(
      const IntegratedState& i_state, const ui::Look& i_look,
      const mvu::Dispatch<IntegratedMsg>& i_dispatch, const Pages& i_pages,
      std::span<const RailButton> i_buttons = {},
      std::span<const RailPage> i_railPages = {});
};

}  // namespace iv::integrated
