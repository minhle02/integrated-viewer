#pragma once

#include "Message.h"
#include "iv/base/Looper.h"

namespace iv::logcat {

// The engine's looper: the session handles its messages on one thread.
using Looper = base::Looper<Message>;

}  // namespace iv::logcat
