#pragma once

#include <variant>

#include "LiveInput.h"
#include "WorkerResult.h"
#include "iv/logcat/api/Request.h"

namespace iv::logcat {

// What a Looper carries.
using Message = std::variant<Request, WorkerResult, LiveInput>;

}  // namespace iv::logcat
