#pragma once

#include <variant>

#include "iv/logcat/engine/LiveInput.h"
#include "iv/logcat/engine/Request.h"
#include "iv/logcat/engine/WorkerResult.h"

namespace iv::logcat {

// What a Looper carries.
using Message = std::variant<Request, WorkerResult, LiveInput>;

}  // namespace iv::logcat
