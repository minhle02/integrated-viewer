#pragma once

#include "Message.h"
#include "iv/base/LooperThread.h"

namespace iv::logcat {

// The thread of the engine's looper.
using LooperThread = base::LooperThread<Message>;

}  // namespace iv::logcat
