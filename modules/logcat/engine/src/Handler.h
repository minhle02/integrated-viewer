#pragma once

#include "Message.h"
#include "iv/base/Handler.h"

namespace iv::logcat {

// Receives the messages of the engine's looper.
using Handler = base::Handler<Message>;

}  // namespace iv::logcat
