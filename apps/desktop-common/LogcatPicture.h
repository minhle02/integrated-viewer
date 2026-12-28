#pragma once

#include <chrono>
#include <functional>

#include "IntegratedOptions.h"
#include "iv/logcat/app/AppUpdate.h"
#include "iv/mvu/Runtime.h"
#include "iv/ui/Window.h"

namespace iv::integrated {

// Sets up the Logcat page for a picture, as the options ask.
class LogcatPicture {
 public:
  // Draws until the log is ready, and does what the options ask on the way: a
  // stream, bookmarks, filters, a search, a selected line and a pause. Whether
  // the log was ready each time before i_deadline.
  static bool setUp(ui::Window& o_window,
                    mvu::Runtime<logcat::AppUpdate>& o_runtime,
                    const Options& i_options,
                    const std::function<void()>& i_draw,
                    std::chrono::steady_clock::time_point i_deadline);
};

}  // namespace iv::integrated
