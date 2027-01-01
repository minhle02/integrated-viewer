#pragma once

#include "WindowSystemAccess.h"

namespace iv::web {

// What the plugins reach of a browser: its tabs. It has no save dialog.
class WebSystemCalls {
 public:
  static apps::WindowSystemAccess::Calls make();
};

}  // namespace iv::web
