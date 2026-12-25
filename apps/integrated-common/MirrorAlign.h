#pragma once

#include "iv/integrated/app/IntegratedState.h"
#include "iv/scrcpy/core/Letterbox.h"

namespace iv::apps {

// The alignment that the shell keeps, as the mirror takes it. The shell does
// not know the mirror, and the mirror does not know the shell.
class MirrorAlign {
 public:
  static scrcpy::Align of(integrated::PictureAlign i_align);
};

}  // namespace iv::apps
