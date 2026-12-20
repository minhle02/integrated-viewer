#pragma once

#include "iv/mvu/Dispatch.h"
#include "iv/terminal/app/TerminalMsg.h"
#include "iv/terminal/app/TerminalState.h"
#include "iv/terminal/ui/QuickDialog.h"
#include "iv/terminal/ui/ScreenView.h"
#include "iv/ui/Look.h"

namespace iv::terminal {

// The whole window of the terminal: the toolbar, the screen, the quick bar and
// the status line. It reads the state and sends messages. What it draws of the
// screen, a ScreenView does.
class TerminalView {
 public:
  // i_screen must outlive this object.
  explicit TerminalView(ScreenView& o_screen);

  void draw(const TerminalState& i_state, const ui::Look& i_look,
            const mvu::Dispatch<TerminalMsg>& i_dispatch);

 private:
  ScreenView& m_screen;
  QuickDialog m_dialog;
};

}  // namespace iv::terminal
