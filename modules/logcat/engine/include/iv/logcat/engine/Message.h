#pragma once

#include <variant>

#include "iv/logcat/engine/Request.h"

namespace iv::logcat {

// What a Looper carries. Worker results join the requests with Session.
using Message = std::variant<Request>;

}  // namespace iv::logcat
