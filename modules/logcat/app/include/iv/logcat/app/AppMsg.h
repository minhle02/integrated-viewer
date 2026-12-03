#pragma once

#include <optional>
#include <variant>

#include "iv/logcat/app/RequestOrigin.h"
#include "iv/logcat/app/files/FilesMsg.h"
#include "iv/logcat/app/filters/FiltersMsg.h"
#include "iv/logcat/app/log/LogMsg.h"
#include "iv/logcat/engine/Event.h"
#include "iv/logcat/engine/RequestError.h"

// Everything that can happen to the app. A feature is added with one line here
// and one branch in AppUpdate.

namespace iv::logcat {

struct ToFiles {
  FilesMsg msg;
};
struct ToFilters {
  FiltersMsg msg;
};
struct ToLog {
  LogMsg msg;
};
struct EngineEvent {
  Event event;
};

// Whether the engine took a request, for whoever asked to hear.
struct RequestReplied {
  RequestOrigin origin = REQUEST_ORIGIN_APP;
  bool startedLoad = false;
  std::optional<RequestError> error;
};

using AppMsg =
    std::variant<ToFiles, ToFilters, ToLog, EngineEvent, RequestReplied>;

}  // namespace iv::logcat
