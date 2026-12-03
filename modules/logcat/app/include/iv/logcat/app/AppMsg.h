#pragma once

#include <variant>

#include "iv/logcat/app/files/FilesMsg.h"
#include "iv/logcat/app/log/LogMsg.h"
#include "iv/logcat/engine/Event.h"

// Everything that can happen to the app. A feature is added with one line here
// and one branch in AppUpdate.

namespace iv::logcat {

struct ToFiles {
  FilesMsg msg;
};
struct ToLog {
  LogMsg msg;
};
struct EngineEvent {
  Event event;
};

using AppMsg = std::variant<ToFiles, ToLog, EngineEvent>;

}  // namespace iv::logcat
