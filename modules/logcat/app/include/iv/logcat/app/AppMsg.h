#pragma once

#include <variant>

#include "iv/logcat/app/files/FilesMsg.h"
#include "iv/logcat/engine/Event.h"

// Everything that can happen to the app. A feature is added with one line here
// and one branch in AppUpdate.

namespace iv::logcat {

struct ToFiles {
  FilesMsg msg;
};
struct EngineEvent {
  Event event;
};

using AppMsg = std::variant<ToFiles, EngineEvent>;

}  // namespace iv::logcat
