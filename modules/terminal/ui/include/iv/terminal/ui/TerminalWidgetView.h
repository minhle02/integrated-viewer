#pragma once

#include <optional>

#include "iv/mvu/Dispatch.h"
#include "iv/terminal/app/TerminalMsg.h"
#include "iv/terminal/app/TerminalState.h"
#include "iv/terminal/ui/QuickDialog.h"
#include "iv/terminal/ui/ScreenView.h"
#include "iv/ui/Look.h"

namespace iv::terminal {

// The terminal as a widget of a larger window: the toolbar with the user of the
// shell (`as root` or `as shell`), the screen, and the quick bar. It fills the
// Dear ImGui child area that the caller has opened, and does not place itself.
// It reads the state and sends messages.
class TerminalWidgetView {
 public:
  // i_screen must outlive this object.
  explicit TerminalWidgetView(ScreenView& o_screen);

  // What the user asked for in the dialog of the quick commands.
  std::optional<QuickTransfer> draw(
      const TerminalState& i_state, const ui::Look& i_look,
      const mvu::Dispatch<TerminalMsg>& i_dispatch);

 private:
  ScreenView& m_screen;
  QuickDialog m_dialog;
};

}  // namespace iv::terminal
