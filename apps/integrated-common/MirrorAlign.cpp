#include "MirrorAlign.h"

namespace iv::apps {

scrcpy::Align MirrorAlign::of(const integrated::PictureAlign i_align) {
  switch (i_align) {
    case integrated::PICTURE_ALIGN_LEFT:
      return scrcpy::ALIGN_LEFT;
    case integrated::PICTURE_ALIGN_RIGHT:
      return scrcpy::ALIGN_RIGHT;
    case integrated::PICTURE_ALIGN_CENTER:
    case integrated::PICTURE_ALIGN_MAX:
      break;
  }
  return scrcpy::ALIGN_CENTER;
}

}  // namespace iv::apps
