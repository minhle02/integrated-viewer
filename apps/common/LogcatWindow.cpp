#include "LogcatWindow.h"

#include "iv/devicebar/ui/ChangeDeviceDialog.h"
#include "iv/devicebar/ui/DeviceBarView.h"
#include "iv/ui/FullWindow.h"

namespace iv::apps {

logcat::AppViewResult LogcatWindow::draw(
    const LogcatWindowInput& i_input, const ui::Look& i_look,
    logcat::AppViewMemory& o_memory,
    const mvu::Dispatch<devicebar::DeviceBarMsg>& i_bar,
    const mvu::Dispatch<logcat::AppMsg>& i_logcat) {
  ui::FullWindow::begin("logcat");
  devicebar::DeviceBarView::draw({i_input.bar, i_input.devices}, i_look, i_bar);
  const logcat::AppViewResult result =
      logcat::AppView::fill(i_input.logcat, i_look, o_memory, i_logcat);
  ui::FullWindow::end();
  devicebar::ChangeDeviceDialog::draw(i_input.bar, CHANGE_QUESTION, i_look,
                                      i_bar);
  return result;
}

}  // namespace iv::apps
