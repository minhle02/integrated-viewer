#pragma once

#include <mutex>

#include "iv/platform/Picture.h"

namespace iv::platform {

// Hands the newest picture from the thread that decodes to the one that draws.
// It holds two pictures and swaps them, so no picture is copied again, and a
// picture that nobody took is dropped for a newer one.
class PictureSlot {
 public:
  // Takes i_picture as the newest, and gives back the older one to be written
  // over, whatever is in it.
  void put(Picture& o_picture);

  // Swaps the newest picture into o_picture, if one came since the last take.
  // False if there is none new.
  bool take(Picture& o_picture);

 private:
  std::mutex m_mutex;
  Picture m_picture;
  bool m_isNew = false;
};

}  // namespace iv::platform
