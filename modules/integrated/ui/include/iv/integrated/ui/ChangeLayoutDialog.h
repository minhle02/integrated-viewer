#pragma once

#include <string_view>

#include "iv/integrated/app/IntegratedMsg.h"
#include "iv/integrated/app/IntegratedState.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::integrated {

// The question that a change of the layout asks when it would stop a widget.
// It is open while the state has a pending layout. Yes confirms. No, Escape,
// and a click outside the dialog cancel.
class ChangeLayoutDialog {
 public:
  // i_question is the app's text, which names what the change stops.
  static void draw(const IntegratedState& i_state, std::string_view i_question,
                   const ui::Look& i_look,
                   const mvu::Dispatch<IntegratedMsg>& i_dispatch);
};

}  // namespace iv::integrated
