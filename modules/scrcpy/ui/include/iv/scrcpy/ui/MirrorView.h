#pragma once

#include "iv/mvu/Dispatch.h"
#include "iv/scrcpy/app/MirrorMsg.h"
#include "iv/scrcpy/app/MirrorState.h"
#include "iv/scrcpy/ui/Screen.h"
#include "iv/ui/Look.h"

namespace iv::scrcpy {

// The whole window of the scrcpy viewer: the toolbar, the picture of the
// device, and the status line. It reads the state and sends messages. What it
// draws of the picture, a Screen does.
class MirrorView {
 public:
  // i_screen must outlive this object.
  explicit MirrorView(Screen& o_screen);

  void draw(const MirrorState& i_state, const ui::Look& i_look,
            const mvu::Dispatch<MirrorMsg>& i_dispatch);

 private:
  Screen& m_screen;
};

}  // namespace iv::scrcpy
