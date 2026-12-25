#pragma once

#include "iv/mvu/Dispatch.h"
#include "iv/scrcpy/app/MirrorMsg.h"
#include "iv/scrcpy/app/MirrorState.h"
#include "iv/scrcpy/core/Letterbox.h"
#include "iv/scrcpy/ui/Overlay.h"
#include "iv/scrcpy/ui/Screen.h"
#include "iv/ui/Look.h"

namespace iv::scrcpy {

// The scrcpy viewer as a widget of a larger window: the toolbar without the
// device drop-down, and the picture, and no status line. It fills the Dear
// ImGui child area that the caller has opened, and does not place itself. It
// reads the state and sends the messages that MirrorView does.
class ScrcpyWidgetView {
 public:
  // i_screen, and i_overlay if it is not null, must outlive this object. With
  // an overlay, the toolbar has a button that opens it, and the window of the
  // overlay stays inside the picture area.
  explicit ScrcpyWidgetView(Screen& o_screen, Overlay* o_overlay = nullptr);

  // i_align puts the picture across its area.
  void draw(const MirrorState& i_state, const ui::Look& i_look,
            const mvu::Dispatch<MirrorMsg>& i_dispatch,
            Align i_align = ALIGN_CENTER);

 private:
  Screen& m_screen;
  Overlay* m_overlay;
};

}  // namespace iv::scrcpy
