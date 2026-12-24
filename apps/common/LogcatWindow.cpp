#include "LogcatWindow.h"

#include "iv/menubar/ui/ChangeDeviceDialog.h"
#include "iv/menubar/ui/MenuBarView.h"
#include "iv/ui/FullWindow.h"

namespace iv::apps {

logcat::AppViewResult LogcatWindow::draw(
    const LogcatWindowInput& i_input, const ui::Look& i_look,
    logcat::AppViewMemory& o_memory,
    const mvu::Dispatch<menubar::MenuBarMsg>& i_bar,
    const mvu::Dispatch<logcat::AppMsg>& i_logcat) {
  ui::FullWindow::begin("logcat");
  menubar::MenuBarView::draw({i_input.bar, i_input.devices}, i_look, i_bar);
  const logcat::AppViewResult result =
      logcat::AppView::fill(i_input.logcat, i_look, o_memory, i_logcat);
  ui::FullWindow::end();
  menubar::ChangeDeviceDialog::draw(i_input.bar, CHANGE_QUESTION, i_look,
                                    i_bar);
  return result;
}

}  // namespace iv::apps
